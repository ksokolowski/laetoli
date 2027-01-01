// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "systems/frame.hpp"

#include "core/places.hpp"
#include "core/word.hpp"
#include "systems/camera.hpp"
#include "core/timer.hpp"
#include "core/video.hpp"
#include "systems/draw_frame.hpp"
#include "systems/draw_tiles.hpp"
#include "systems/entities.hpp"
#include "systems/level_rules.hpp"
#include "systems/sparkles.hpp"
#include "systems/platforms.hpp"
#include "systems/player.hpp"
#include "systems/rising_walls.hpp"
#include "systems/warps.hpp"
#include "systems/sprites.hpp"

namespace systems {
namespace {

using core::as_signed;
using core::Records;
using core::wrap16;

// cs:581e: a marker's life. It masks the high bits before testing for the empty value, so an empty slot wraps and counts up too.
void age_trail_markers(core::State& s) {
    for (auto& marker : s.trail) {
        const std::uint16_t age = marker.kind & 0x1fff;
        if (age == 0xffff) continue;
        const auto next = static_cast<std::uint16_t>(age + 1);
        --marker.y;
        marker.kind = next < 0x3a ? next : 0xffff;
    }
}

// cs:67d7: all five letters, and all three of the others.
void check_bonus_sets(core::State& s) {
    Records& r = s.records;
    if (r.b(0x6ca7) == 0x1f) {
        r.set_w(0xa336, s.player_x);
        r.set_w(0xa338, wrap16(s.player_y - 0x70));
        r.set_w(0xa33a, 0x6e);
        burst_pickups(s, 1, 0, 0);
        r.set_b(0x6ca7, 0);
        r.set_b(0x6bff, 1);
        s.letters_flash = 0x2c;
    } else if ((r.b(0x6ca8) & 0x38) == 0x38) {
        r.set_b(0x6ca8, r.b(0x6ca8) & 0xc7);
        s.invincible_left = 0x294;
    }
}

// cs:4c30: the screen shakes for a while after a blow.
void run_shake(core::State& s) {
    if (s.shake_left == 0) return;
    if (s.shake_left == 1) {
        s.shake = 0;
        return;
    }
    std::uint16_t offset = 0;
    if ((s.frame_count & 1) != 0) {
        if (s.move_anim != 5 && s.move_anim != 0x20) s.player_y = wrap16(s.player_y - 3);
        s.shake_left = static_cast<std::uint8_t>(s.shake_left + 1);
        offset = s.shake_left;
    }
    s.shake = offset;
}

// cs:54ab: sparkles, which nothing so far has started.
// cs:4cba: an exit that's been told where it goes: on, with a wipe, or to the tally.
Step leave_by_exit(core::State& s) {
    Records& r = s.records;
    const std::uint8_t number = r.b(core::place::kLevelNumber);
    if (!rules_of_level(number).ends_with_tally) {
        r.set_b(core::place::kLevelNumber, static_cast<std::uint8_t>(number + 1));
        return Step::LevelLeft;
    }
    if (r.b(core::place::kPaletteIsDark) != 0) {  // cs:4cd2: the colours come back as the level closes
        r.set_b(core::place::kPaletteGoingDark, 0);
        r.set_b(core::place::kPaletteGoingLight, 1);
        r.set_b(core::place::kPaletteStep, 0);
    }
    return Step::LevelEnded;
}

// cs:4c74: kind 0x102. Below level 11 its entry says where, with a wipe. From there on, it's back by way of the level the entry's for.
Step leave_by_table(core::State& s, const core::ProgramData& data) {
    Records& r = s.records;
    const std::uint8_t number = r.b(core::place::kLevelNumber);
    if (rules_of_level(number).leaves_by_table) {
        r.set_b(core::place::kLevelNumber, way_out_of(data, number));
        return Step::LevelLeft;
    }
    r.set_b(core::place::kLevelNumber, entry_leading_to(data, number));
    return leave_by_exit(s);
}

// cs:4c69: how a level ends, by way of a death, the demo's end or an exit.
Step check_level_end(core::State& s, const core::ProgramData& data) {
    const Records& r = s.records;
    if (r.b(core::place::kLevelExit) == 1) return leave_by_exit(s);
    if (r.b(core::place::kLevelExit) != 0) return leave_by_table(s, data);
    if (s.dying == 1 || s.demo_over == 1) return Step::LifeLost;  // cs:4f6c and cs:5063, which both begin at cs:509d
    if (s.demo_over == 0xff) return Step::GameEnded;  // cs:5034
    return Step::Done;
}

// cs:45b7: a life for each 25,000 of the score.
Step check_score_lives(core::State& s, const core::ProgramData& data) {
    Records& r = s.records;
    if (s.dying != 0) return Step::Done;
    const std::uint32_t score = static_cast<std::uint32_t>(r.w(0x6c10)) << 16 | r.w(0x6c0e);
    const auto earned = static_cast<std::uint16_t>(score / 0x61a8);
    const auto owed = static_cast<std::uint16_t>(earned - r.w(0x6c0c));
    if (owed == 0) return Step::Done;
    r.set_w(0x6c0c, earned);
    // cs:45d3 counts down the low byte as signed, however many are owed.
    for (auto left = static_cast<std::uint8_t>(owed); static_cast<std::int8_t>(--left) >= 0;) {
        if (gain_life(s) == Step::NotWritten) return Step::NotWritten;
    }
    add_effect(s, data, s.player_x, s.player_y, kLifeEffect);
    return Step::Done;
}

void draw_view(core::State& s, const core::ProgramData& data, core::MapView map) {
    animate_tiles(s, data, map);
    redraw_view(s, data, map);
    if (s.video != nullptr) copy_view_to_page(s, *s.video);
    draw_chains(s, data);
    mark_sprites(s, data);
    draw_front_over_sprites(s, data, map);
}

// cs:1c65: three ticks of the timer pace a frame.
void run_clock(core::State& s) {
    core::advance_timer(s, 3);
    s.records.set_w(0x27ee, s.timer_ticks);
}

}  // namespace

// cs:3922: the wind picks up by the level's schedule, and each frame moves its particles.
void run_wind(core::State& s, const core::ProgramData& data) {
    Records& r = s.records;
    r.set_w(0x2dbe, wrap16(r.w(0x2dbe) + 1));
    if ((s.frame_count & 3) == 0) {
        const std::uint16_t step = r.w(0x2dbc);
        const std::uint16_t starts = data.word(step);
        if (starts != 0xffff) {
            const std::uint16_t now = r.w(0x2dbe);
            if (starts < now) {
                s.wind = wrap16(s.wind + data.word(wrap16(step + 2)));
                if (data.word(wrap16(step + 6)) < now) r.set_w(0x2dbc, wrap16(step + 6));
            }
            int wind = as_signed(s.wind);
            if (wind < 0) wind = 0;
            const int limit = as_signed(data.word(wrap16(step + 4)));
            if (limit < wind) wind = limit;
            s.wind = wrap16(wind);
        }
    }
    if (s.wind == 0) return;
    for (int i = 0; i < s.wind; ++i) {
        const auto at = static_cast<std::uint16_t>(0x6ca9 + i * 2);
        const auto moved = wrap16(r.w(at) + 0x4f);
        r.set_w(at, moved);
        auto on_screen = static_cast<std::uint16_t>(wrap16(moved - s.camera_col) & 0x1fff);
        if (on_screen >= 0x1b58) {
            on_screen = static_cast<std::uint16_t>(on_screen - 0x1b58);
            r.set_w(at, on_screen);
        }
        if (s.video == nullptr) continue;
        // cs:39ac: a streak, with the older half a row longer.
        const auto bits = static_cast<std::uint16_t>(0x302 << (((moved & 0xff) >> 7 | (moved & 0xff) << 1) & 3));
        or_view_byte(*s.video, wrap16(on_screen + s.back_page), static_cast<std::uint8_t>(bits));
        if (s.wind - i > s.wind >> 1) or_view_byte(*s.video, wrap16(on_screen + s.back_page + 0x28), static_cast<std::uint8_t>(bits >> 8));
    }
    const std::uint8_t slot = scatter_random(r);
    const std::uint8_t high = scatter_random(r);
    const std::uint8_t low = scatter_random(r);
    r.set_w(static_cast<std::uint16_t>(0x6ca9 + slot * 2), static_cast<std::uint16_t>(high << 8 | low));
}

Step run_things_without_player(core::State& s, const core::ProgramData& data, core::MapView map) {
    age_trail_markers(s);
    if (run_enemies(s, data, map) == Step::NotWritten) return Step::NotWritten;
    run_thrown(s, data);
    run_pickups(s, data, map);
    run_effects(s);
    return Step::Done;
}

Step draw_view_and_flip(core::State& s, const core::ProgramData& data, core::MapView map) {
    draw_view(s, data, map);
    run_sparkles(s);
    run_wind(s, data);
    flip_pages(s);
    run_clock(s);
    return Step::Done;
}

Step end_of_frame(core::State& s, const core::ProgramData& data) {
    if (check_score_lives(s, data) == Step::NotWritten) return Step::NotWritten;
    draw_status_bar(s, data);
    flip_pages(s);
    run_clock(s);
    run_palette_effect(s, data);
    check_bonus_sets(s);
    run_shake(s);
    return Step::Done;
}

void run_palette_effect(core::State& s, const core::ProgramData& data) {
    Records& r = s.records;
    const bool light = r.b(core::place::kPaletteGoingLight) != 0;
    if (r.b(core::place::kPaletteGoingDark) == 0 && !light) return;
    const auto step = static_cast<std::uint8_t>(r.b(core::place::kPaletteStep) + 1);
    r.set_b(core::place::kPaletteStep, step);
    const std::uint16_t level = data.word(static_cast<std::uint16_t>(0x2d00 + r.b(core::place::kLevelNumber) * 2));
    const std::uint16_t from = light ? 0xacb7 : level;
    const std::uint16_t to = light ? level : 0xacb7;
    s.palette_now.resize(48);
    bool moving = false;
    for (std::uint16_t i = 0; i < 48; ++i) {
        const std::uint8_t start = data.byte(wrap16(from + i));
        const std::uint8_t end = data.byte(wrap16(to + i));
        const auto apart = static_cast<std::uint8_t>(start - end);
        const bool rising = (apart & 0x80) != 0;
        const auto size = static_cast<std::uint8_t>(rising ? -apart : apart);
        if (size <= step) {
            s.palette_now[i] = end;
        } else {
            s.palette_now[i] = static_cast<std::uint8_t>(rising ? start + step : start - step);
            moving = true;
        }
    }
    if (moving) return;
    r.set_b(core::place::kPaletteGoingDark, 0);
    r.set_b(core::place::kPaletteGoingLight, 0);
}

Step run_frame(core::State& s, const core::ProgramData& data, core::MapView map) {
    age_trail_markers(s);
    if (weapon_hits(s, data, map) == Step::NotWritten) return Step::NotWritten;
    if (run_enemies(s, data, map) == Step::NotWritten) return Step::NotWritten;
    run_thrown(s, data);
    run_pickups(s, data, map);
    run_effects(s);
    if (move_platforms(s, data, map) == Step::NotWritten) return Step::NotWritten;
    if (player_phase(s, data, map) == Step::NotWritten) return Step::NotWritten;
    if (player_contact(s, data) == Step::NotWritten) return Step::NotWritten;
    list_bonuses(s);
    if (check_warps(s, data, map) == Step::NotWritten) return Step::NotWritten;
    check_rising_walls(s, data, map);
    follow_player(s, data, map);
    draw_view(s, data, map);
    run_sparkles(s);
    run_wind(s, data);
    if (const Step end = check_level_end(s, data); end != Step::Done) return end;
    return end_of_frame(s, data);
}

}  // namespace systems
