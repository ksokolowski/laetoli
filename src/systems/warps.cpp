// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "systems/warps.hpp"

#include "core/places.hpp"
#include "core/timer.hpp"
#include "core/word.hpp"
#include "systems/camera.hpp"
#include "systems/draw_frame.hpp"
#include "systems/draw_tiles.hpp"
#include "systems/entities.hpp"
#include "systems/frame.hpp"
#include "systems/level_rules.hpp"
#include "systems/platforms.hpp"
#include "systems/sparkles.hpp"
#include "systems/special_enemies.hpp"
#include "systems/sprites.hpp"

namespace systems {
namespace {

using core::Records;
using core::wrap16;

// cs:5361 and cs:5377: the camera walks to the warp's far end.
Step walk_camera_to(core::State& s, const core::ProgramData& data, core::MapView map, std::uint16_t place) {
    const auto row = static_cast<std::uint8_t>(place >> 8);
    const auto col = static_cast<std::uint8_t>(place);
    int moved = 0;
    while (static_cast<std::uint8_t>(s.camera_row) != row) {
        if (static_cast<std::uint8_t>(s.camera_row) > row) {
            scroll_up(s, data, map, 0x10);
        } else {
            scroll_down(s, data, map, 0x10);
        }
        if (++moved > 0x400) return not_written(s, 0x5361);  // the original would hang here
    }
    while (static_cast<std::uint8_t>(s.camera_col) != col) {
        if (static_cast<std::uint8_t>(s.camera_col) > col) {
            scroll_left(s, data, map);
        } else {
            scroll_right(s, data, map);
        }
        if (++moved > 0x400) return not_written(s, 0x5377);
    }
    return Step::Done;
}

// cs:5326: through a warp. Its far end's phases run here too, so the first view's right.
Step take_warp(core::State& s, const core::ProgramData& data, core::MapView map, std::uint16_t warp) {
    Records& r = s.records;
    s.speed_x = 0;
    s.speed_y = 0;
    close_view(s);  // cs:30c6
    const std::uint16_t right_edge = r.w(0x8164);
    r.set_w(0x8164, 0xec);
    const std::uint16_t arrive = r.w(wrap16(warp + 4));
    s.player_x = static_cast<std::uint16_t>((arrive & 0xff) << 4);
    s.player_y = static_cast<std::uint16_t>((arrive >> 8) << 4);
    if (walk_camera_to(s, data, map, r.w(wrap16(warp + 2))) == Step::NotWritten) return Step::NotWritten;
    r.set_w(0x8164, right_edge);
    s.camera_held = r.b(wrap16(warp + 6));
    s.warp_ready = 0;
    if (rules_of(data).has_tree_enemy) start_tree_fight(s);
    redraw_view(s, data, map);
    if (s.video != nullptr) copy_view_to_page(s, *s.video);
    if (move_platforms(s, data, map) == Step::NotWritten) return Step::NotWritten;
    list_bonuses(s);
    if (run_enemies(s, data, map) == Step::NotWritten) return Step::NotWritten;
    mark_sprites(s, data);
    draw_front_over_sprites(s, data, map);
    run_sparkles(s);
    run_wind(s, data);
    open_view(s);  // cs:3054
    if (s.video != nullptr) copy_view_to_front(s, *s.video);
    // Its fades wait on 38 of the screen's retraces, and how those fall against the timer depends on the machine: 43 to 49 ticks were seen.
    constexpr int kUsualWarpTicks = 46;
    core::advance_timer(s, (s.next_warp_ticks != 0 ? s.next_warp_ticks : kUsualWarpTicks) - 3);
    return Step::Done;
}

}  // namespace

constexpr std::uint16_t kWarps = 0x8367;
constexpr int kWarpCount = 0x14, kWarpBytes = 7;

std::vector<std::uint16_t> warp_entries(const core::State& s) {
    std::vector<std::uint16_t> entries;
    for (int i = 0; i < kWarpCount; ++i) {
        const std::uint16_t at = s.records.w(static_cast<std::uint16_t>(kWarps + i * kWarpBytes));
        if (at != 0 && at != 0xffff) entries.push_back(at);
    }
    return entries;
}

void finish_level(core::State& s) { s.records.set_b(core::place::kLevelExit, 1); }

Step check_warps(core::State& s, const core::ProgramData& data, core::MapView map) {
    if (s.warp_ready == 0 || s.has_glider != 0) return Step::Done;
    const auto here = static_cast<std::uint16_t>((core::sar4(s.player_y) & 0xff) << 8 | (core::sar4(s.player_x) & 0xff));
    for (int i = 0; i < 0x14; ++i) {
        const auto warp = static_cast<std::uint16_t>(0x8367 + i * 7);
        if (s.records.w(warp) == here) return take_warp(s, data, map, warp);
    }
    return Step::Done;
}

}  // namespace systems
