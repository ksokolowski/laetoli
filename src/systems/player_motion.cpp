// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "systems/player_motion.hpp"

#include "core/word.hpp"
#include "systems/camera.hpp"
#include "systems/entities.hpp"
#include "systems/sound.hpp"

namespace systems {
namespace {

using core::as_signed;
using core::ProgramData;
using core::Records;
using core::State;
using core::wrap16;
using entity::kThrownCount;
using entity::kThrownKind;
using entity::kThrownSlots;
using entity::kThrownSpeedX;
using entity::kThrownSpeedY;

constexpr std::uint16_t kAnimSlots = 0x7cdf;     // cs:5ded
constexpr std::uint16_t kRisingSpeeds = 0x79ce;  // cs:5f57
constexpr std::uint16_t kIdlePeriods = 0x79e0;   // cs:5dc9
constexpr std::uint8_t kRisingSteps = 9;
constexpr std::uint16_t kFacingBit = 0x8000;
constexpr std::uint16_t kFrameBits = 0x1fff;

std::uint16_t facing_of(const State& s) { return (s.facing_word & 0x80) ? kFacingBit : 0; }

// cs:62ec
void drag_x(State& s) {
    s.speed_x = wrap16(s.speed_x - (s.wind >> 3));
    if (as_signed(s.speed_x) < -0x60) s.speed_x = wrap16(-0x60);
}

}  // namespace

// cs:6333: towards zero. Compares the magnitude unsigned, as the original does.
void slow_down(State& s) {
    const bool negative = (s.speed_x & 0x8000) != 0;
    const std::uint16_t magnitude = negative ? wrap16(-s.speed_x) : s.speed_x;
    const int shift = s.speed_x_shift & 31;
    const std::uint16_t loss = shift >= 16 ? 0 : static_cast<std::uint16_t>(0xc >> shift);
    const std::uint16_t left = magnitude < loss ? 0 : wrap16(magnitude - loss);
    s.speed_x = negative ? wrap16(-left) : left;
}

namespace {

// cs:62b1
void accelerate_x(State& s, std::int16_t limit) {
    const std::int16_t push = s.any_move_input != 0 ? as_signed(wrap16(s.facing_word << 4)) : std::int16_t{0};
    const int shift = s.speed_x_shift & 31;
    const std::int16_t wanted = as_signed(wrap16(s.speed_x + (push >> (shift > 15 ? 15 : shift))));
    if (wanted >= limit) {
        s.speed_x = wrap16(limit);
    } else {
        s.speed_x = wrap16(wanted > -limit ? wanted : -limit);
    }
}

Step attack(State& s, const ProgramData& program, std::uint8_t id);

// cs:6309
void fall_under_limit(State& s) {
    const bool slowed = s.gliding == 1;
    const int limit = slowed ? 0x18 : 0xc0;
    const int wanted = as_signed(wrap16(s.speed_y + (slowed ? 4 : 0x10)));
    s.speed_y = wrap16(wanted < limit ? wanted : limit);
}

}  // namespace

// cs:638b: shows the entry at position, where a negative word loops back, and moves on.
void show_anim_entry(State& s, const ProgramData& program, std::uint16_t position) {
    std::uint16_t entry = program.word(position);
    if (entry & 0x8000) {
        position = wrap16(position + entry);
        entry = program.word(position);
    }
    s.sprite_flags = static_cast<std::uint8_t>(entry >> 8);
    s.sprite_frame = static_cast<std::uint16_t>((entry & kFrameBits) | facing_of(s));
    s.anim_position = wrap16(position + 2);
}

namespace {

// cs:635d, then cs:638b.
void play_ground_anim(State& s, const ProgramData& program, std::uint16_t slot, std::uint8_t id) {
    if (s.ground_anim != id) {
        s.ground_anim = id;
        s.anim_position = program.word(wrap16(slot + kAnimSlots));
    }
    show_anim_entry(s, program, s.anim_position);
}

// cs:5ded: the first entry of the caller's slot, held.
void hold_caller_anim(State& s, const ProgramData& program, std::uint16_t caller_slot) {
    s.anim_position = program.word(wrap16(caller_slot + kAnimSlots));
    s.sprite_frame = static_cast<std::uint16_t>(program.word(s.anim_position) | facing_of(s));
    s.ground_anim = 0;
}

// cs:5d17: moving quickly. Facing against the motion is the skid's hold.
void walk_or_skid(State& s, const ProgramData& program, std::uint16_t caller_slot) {
    if (((s.sprite_frame ^ s.speed_x) & 0x8000) != 0) {
        hold_caller_anim(s, program, caller_slot);
        return;
    }
    play_ground_anim(s, program, 0x24, 0x12);
    if ((s.frame_count & 3) == 0) drop_trail_marker(s);  // cs:5e11
}

// cs:5dc9: within a period of the clock, the idle animation.
void idle_or_hold(State& s, const ProgramData& program, std::uint16_t caller_slot) {
    const std::uint16_t t = s.clock_low & 0x1ff;
    for (std::uint16_t at = kIdlePeriods; t >= program.word(at); at = wrap16(at + 4)) {
        if (t < program.word(wrap16(at + 2))) {
            play_ground_anim(s, program, 0x22, 0x11);
            return;
        }
    }
    hold_caller_anim(s, program, caller_slot);
}

// cs:5d83. The camera's moves here draw too, which comes with the scrolling's drawing.
Step look_around(State& s, const ProgramData& program, core::MapView map) {
    play_ground_anim(s, program, 0x26, 0x13);
    if ((s.camera_lock_flags & 2) != 0 || s.camera_held != 0) return Step::Done;
    const std::uint16_t on_screen = wrap16(wrap16(as_signed(s.player_x) >> 4) - s.camera_col);
    if ((s.sprite_frame & kFacingBit) != 0) {
        if (on_screen < 0x11) scroll_left(s, program, map);
    } else if (on_screen > 2) {
        scroll_right(s, program, map);
    }
    return Step::Done;
}

// cs:5d49
Step stand_still(State& s, const ProgramData& program, core::MapView map, std::uint16_t caller_slot) {
    const bool input = (s.input_right & s.input_left) != 0 || s.input_centre != 0;
    if (s.running_for >= 0x1e && !input) {
        s.running_for = static_cast<std::uint8_t>(s.running_for - 3);
        play_ground_anim(s, program, 0x20, 0x10);
        return Step::Done;
    }
    if (input && s.on_platform == 0) return look_around(s, program, map);
    idle_or_hold(s, program, caller_slot);
    return Step::Done;
}

// cs:6374, then cs:638b.
void play_move_anim(State& s, const ProgramData& program, std::uint8_t id, std::uint16_t slot) {
    if (s.move_anim != id) {
        s.move_anim = id;
        s.anim_position = program.word(wrap16(kAnimSlots + slot));
    }
    show_anim_entry(s, program, s.anim_position);
}

void play_move_anim(State& s, const ProgramData& program, std::uint8_t id) { play_move_anim(s, program, id, static_cast<std::uint16_t>(id * 2)); }

// cs:5eb7
void build_up_6bce(State& s) {
    if (s.weapon_charge <= 0x30) s.weapon_charge = static_cast<std::uint8_t>(s.weapon_charge + 2);
}

// cs:5ec4
void walk(State& s, const ProgramData& program, std::uint8_t id, std::uint16_t slot) {
    const std::uint16_t speed = (s.speed_x & 0x8000) != 0 ? wrap16(-s.speed_x) : s.speed_x;
    if (as_signed(speed) >= 0x40 && s.has_glider != 0) {
        s.glider_run = core::saturating_inc(s.glider_run);
        if (s.glider_run == 0x17) drop_trail_marker(s);
    }
    s.running_for = core::saturating_inc(s.running_for);
    accelerate_x(s, 0x50);
    drag_x(s);
    play_move_anim(s, program, id, slot);
}

// cs:5e96
void crouch(State& s, const ProgramData& program, std::uint8_t id, std::uint16_t slot) {
    s.glider_run = 0;
    s.warp_ready = 4;
    play_move_anim(s, program, id, slot);
    slow_down(s);
    build_up_6bce(s);
}

// cs:5cce. cs:6333 leaves the speed in the register that holds the state, so the state recorded here is the speed's low byte.
void slide(State& s, const ProgramData& program, std::uint8_t id) {
    drag_x(s);
    slow_down(s);
    play_move_anim(s, program, static_cast<std::uint8_t>(s.speed_x), static_cast<std::uint16_t>(id * 2));
}

// cs:5e62
Step crawl(State& s, const ProgramData& program, core::MapView map, std::uint8_t id) {
    s.running_for = 0;
    s.warp_ready = 4;
    build_up_6bce(s);
    const std::uint16_t speed = (s.speed_x & 0x8000) != 0 ? wrap16(-s.speed_x) : s.speed_x;
    if (speed > 0x20) return on_ground(s, program, map, static_cast<std::uint16_t>(id * 2));
    accelerate_x(s, 0x20);
    play_move_anim(s, program, static_cast<std::uint8_t>(speed), static_cast<std::uint16_t>(id * 2));  // the speed is what's in the register here too
    return Step::Done;
}

// cs:6081: where the weapon's sprite goes for this frame of the player's.
void place_weapon(State& s, const ProgramData& program, std::uint16_t weapon_row) {
    const std::uint16_t table = program.word(wrap16(0x7b04 + weapon_row));
    const std::uint16_t frame = s.sprite_frame & kFrameBits;
    for (std::uint16_t at = table;; at = wrap16(at + 8)) {
        const std::uint16_t entry = program.word(at);
        if (entry == 0x55aa) return;
        if (entry != frame) continue;
        std::uint16_t sprite = program.word(wrap16(at + 2));
        std::uint16_t offset_x = program.word(wrap16(at + 4));
        if ((s.sprite_frame & kFacingBit) != 0) {
            sprite |= kFacingBit;
            offset_x = wrap16(-offset_x);
        }
        s.weapon_frame = sprite;
        s.weapon_x = wrap16(s.player_x + core::sar4(s.speed_x) - offset_x);
        s.weapon_y = wrap16(s.player_y + core::sar4(s.speed_y) - program.word(wrap16(at + 6)));
        return;
    }
}

// cs:5fd2: the frame the blow lands.
void strike(State& s, const ProgramData& program, std::uint16_t weapon_row) {
    s.attack_lock = program.byte(wrap16(0x7b06 + weapon_row));
    const std::uint8_t sound = s.weapon == 0 ? 5 : (s.weapon == 1 ? 0 : 0xa);
    play_sound(s, program, sound);
    std::uint16_t kick = 0;
    if (s.move_anim != 6) {
        kick = s.move_anim == 3 ? 0xffe0 : 0xffd0;
        if (s.move_anim != 3 && (s.frame_count & 3) == 0) drop_trail_marker(s);  // cs:5e11
    }
    if (s.on_platform == 0) s.speed_y = wrap16(s.speed_y + kick);
}

// cs:627c: where the search ends, past the last slot, when none is free.
std::uint16_t find_free_thrown(const State& s) {
    std::uint16_t slot = kThrownSlots;
    for (int i = 0; i < kThrownCount; ++i, slot = wrap16(slot + entity::kStride)) {
        if (s.records.w(wrap16(slot + entity::kFrame)) == entity::kNone) return slot;
    }
    return slot;
}

// cs:601c: it leaves from where the weapon last was. The table's tail holds its speeds, then its frames.
void throw_weapon(State& s, const ProgramData& program, std::uint16_t weapon_row, std::uint16_t slot) {
    Records& r = s.records;
    r.set_b(wrap16(slot + kThrownKind), (program.byte(wrap16(0x7b08 + weapon_row)) >> 1) & 3);
    std::uint16_t at = program.word(wrap16(0x7b04 + weapon_row));
    do {
        at = wrap16(at + 2);
    } while (program.word(at) != 0x55aa);
    at = wrap16(at + 6);
    r.set_w(wrap16(slot + entity::kAnim), at);
    std::uint16_t frame = program.word(at);
    std::uint16_t speed_x = program.word(wrap16(at - 4));
    const std::uint16_t speed_y = program.word(wrap16(at - 2));
    r.set_w(wrap16(slot + kThrownSpeedY), speed_y);
    if ((s.facing_word & 0x80) != 0) {
        frame |= kFacingBit;
        speed_x = wrap16(-speed_x);
    }
    r.set_w(wrap16(slot + entity::kFrame), frame);
    r.set_w(wrap16(slot + kThrownSpeedX), speed_x);
    r.set_w(slot, wrap16(s.weapon_x + core::sar4(speed_x)));
    r.set_w(wrap16(slot + entity::kY), wrap16(s.weapon_y + core::sar4(speed_y)));
    // cs:60ae, with what's left in the registers: its speeds, in sixteenths, and the slot.
    s.weapon_frame = entity::kNone;
    s.weapon_x = wrap16(s.player_x + core::sar4(s.speed_x) - core::sar4(speed_x));
    s.weapon_y = wrap16(s.player_y + core::sar4(s.speed_y) - r.w(wrap16(slot + 6 + core::sar4(speed_y))));
}

// cs:607a, in the air: no weapon sprite. Its offsets are what's left in the registers: nothing in x, as the platform loop before this
// phase ends with cx at 0, and in y a word indexed by the weapon's row: of the player's own record, or past the thrown slots after a search
// that found none free, as weapons 2 and 3 always search.
void hide_weapon_in_air(State& s, std::uint16_t weapon_row, std::uint16_t searched_to) {
    std::uint16_t taken = 0;
    if (weapon_row == 0) {
        taken = s.speed_x;
    } else if (weapon_row == 5) {
        taken = static_cast<std::uint16_t>(s.move_anim | (s.anim_position & 0xff) << 8);
    } else {
        taken = s.records.w(wrap16(searched_to + 6 + weapon_row));
    }
    s.weapon_frame = 0xffff;
    s.weapon_x = wrap16(s.player_x + core::sar4(s.speed_x));
    s.weapon_y = wrap16(s.player_y + core::sar4(s.speed_y) - taken);
}

// cs:5f96
Step attack(State& s, const ProgramData& program, std::uint8_t id) {
    play_move_anim(s, program, id);
    slow_down(s);
    s.running_for = core::saturating_inc(s.running_for);
    const std::uint16_t row = static_cast<std::uint16_t>(s.weapon * 5);
    const std::uint8_t reach = program.byte(wrap16(0x7b07 + row));
    s.weapon_reach = s.weapon_charge != 0 ? static_cast<std::uint8_t>(reach << 2) : reach;
    s.attacking = (s.sprite_flags & 0x40) ^ 0x40;
    if (s.attacking == 0) {
        strike(s, program, row);
        std::uint16_t searched_to = 0;
        if ((program.byte(wrap16(0x7b08 + row)) & 1) != 0) {
            searched_to = find_free_thrown(s);
            if (searched_to != wrap16(kThrownSlots + kThrownCount * entity::kStride)) {
                throw_weapon(s, program, row, searched_to);
                return Step::Done;
            }
        }
        if (s.falling_frames != 0) {
            hide_weapon_in_air(s, row, searched_to);
            return Step::Done;
        }
    }
    place_weapon(s, program, row);
    return Step::Done;
}

}  // namespace

// cs:5e18
void drop_trail_marker(State& s) { drop_trail_marker_at(s, s.player_x, s.player_y); }

void drop_trail_marker_at(State& s, std::uint16_t x, std::uint16_t y) {
    s.trail[s.trail_next] = {x, y, 0x35};
    s.trail_next = s.trail_next == 0 ? static_cast<std::uint8_t>(s.trail.size() - 1) : static_cast<std::uint8_t>(s.trail_next - 1);
}

void fall(State& s) {
    accelerate_x(s, 0x50);
    fall_under_limit(s);
    if (s.has_glider != 0) {
        s.sprite_frame = static_cast<std::uint16_t>((s.speed_y & 0x8000 ? 0x2d : 0x2e) | ((s.facing_word & 0x80) << 8));
        return;
    }
    if (as_signed(s.speed_y) <= 0) return;
    s.jump_wait = 6;
    if (s.attacking != 0) return;
    s.sprite_frame = static_cast<std::uint16_t>((s.falling_frames < 0xc ? 0xc : 0xd) | ((s.facing_word & 0x80) << 8));
}

Step run_move_state(State& s, const ProgramData& program, core::MapView map, std::uint8_t id) {
    const auto slot = static_cast<std::uint16_t>(id * 2);
    const bool attacking_first = s.attacking != 0;  // cs:5f93, from each state but a slide's
    if (id == 8) {
        slide(s, program, id);
        return Step::Done;
    }
    if (id == 3 || id == 6 || id == 7) return attack(s, program, id);
    if (attacking_first) return attack(s, program, s.move_anim);
    switch (id) {
        case 0: return on_ground(s, program, map, slot);
        case 1: walk(s, program, id, slot); return Step::Done;
        case 2: return rise_step(s, program, map, slot);
        case 4: return crawl(s, program, map, id);
        case 5: crouch(s, program, id, slot); return Step::Done;
        default: return not_written(s, 0x7d2f);
    }
}

// cs:5f13: after a run up, it lifts off.
static void glider_lift_off(State& s, const ProgramData& program) {
    if (s.glider_run < kGliderRunUp) {
        rise(s, program);
        return;
    }
    s.gliding = 1;
    s.records.set_b(kGliderLift, kGliderRunUp);
    s.player_y = wrap16(s.player_y - 3);
    s.glider_run = 0;
    drag_x(s);
    drag_x(s);
}

// The table at ds:7d2f goes on, 0x40 on, with what the player does holding the glider.
Step run_glider_state(State& s, const ProgramData& program, std::uint8_t id) {
    if (as_signed(s.speed_y) > 0xa0) s.gliding = 1;
    if (id == 8) return Step::Done;  // knocked back: the table's run out, and what it reads next happens to reach a ret, cs:454c
    if (id == 2) {
        glider_lift_off(s, program);
        return Step::Done;
    }
    if (s.attacking != 0) return attack(s, program, s.move_anim);  // cs:5f93
    const auto slot = static_cast<std::uint16_t>(0x40 + id * 2);
    if (id == 1) {
        walk(s, program, id, slot);
    } else {
        crouch(s, program, id, slot);
    }
    return Step::Done;
}

Step on_ground(State& s, const ProgramData& program, core::MapView map, std::uint16_t caller_slot) {
    if (s.attacking != 0) return attack(s, program, s.move_anim);  // cs:5f93
    s.glider_run = 0;
    drag_x(s);
    slow_down(s);
    if (s.on_platform == 0 && s.speed_y != 0) {
        if (s.rise_step > 4) drag_x(s);
        return Step::Done;
    }
    const std::uint16_t speed = (s.speed_x & 0x8000) != 0 ? wrap16(-s.speed_x) : s.speed_x;
    Step step = Step::Done;
    if (speed >= 8) {
        walk_or_skid(s, program, caller_slot);
    } else if (speed != 0) {
        hold_caller_anim(s, program, caller_slot);
    } else {
        step = stand_still(s, program, map, caller_slot);
    }
    s.move_anim = 0;
    return step;
}

Step rise_step(State& s, const ProgramData& program, core::MapView map, std::uint16_t caller_slot) {
    if (s.attacking != 0) return attack(s, program, s.move_anim);  // cs:5f93
    if (s.jump_wait != 0) return on_ground(s, program, map, caller_slot);
    rise(s, program);
    return Step::Done;
}

// cs:5f41
void rise(State& s, const ProgramData& program) {
    s.on_platform = 0;
    const std::uint8_t step = s.rise_step++;
    if (step < kRisingSteps) {
        const std::int16_t speed = as_signed(program.word(wrap16(kRisingSpeeds + 2 * step)));
        s.speed_y = wrap16(s.speed_y + (s.has_glider != 0 ? speed >> 1 : speed));
    } else {
        fall_under_limit(s);
    }
    if (s.speed_x >= 0x30) {
        slow_down(s);
    } else {
        accelerate_x(s, 0x30);
    }
    play_move_anim(s, program, 2);
    drag_x(s);
    drag_x(s);
}

}  // namespace systems
