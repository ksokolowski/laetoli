// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "systems/player.hpp"

#include "systems/glider.hpp"

#include "core/word.hpp"
#include "systems/year_screen.hpp"
#include "systems/text_page.hpp"
#include "systems/end_screens.hpp"
#include "systems/demo.hpp"
#include "systems/keyboard.hpp"
#include "systems/life_lost.hpp"
#include "systems/player_motion.hpp"
#include "systems/player_tiles.hpp"

namespace systems {
namespace {

using core::as_signed;
using core::ProgramData;
using core::sar4;
using core::saturating_dec;
using core::State;
using core::wrap16;

constexpr std::uint16_t kInputToState = 0x7b7f;  // cs:5930
constexpr std::uint8_t kForcedState = 8;
constexpr std::uint8_t kGiveUpKey = 0x3b;   // F1
constexpr std::uint8_t kEndGameKey = 0x3c;  // F2
constexpr std::uint8_t kPauseKey = 0x19;    // P
constexpr std::uint8_t kCtrlKey = 0x1d;
constexpr std::uint8_t kAltKey = 0x38;
constexpr std::uint8_t kSecretKey = 0x11;   // W

// cs:58ca: pressing one way turns the player round.
void update_facing(State& s) {
    s.any_move_input = s.input_left | s.input_right;
    s.any_climb_input = s.input_up | s.input_down;
    std::uint16_t wanted = s.facing_word;
    if (s.input_right != 0 && s.input_left == 0) wanted = 1;
    if (s.input_right == 0 && s.input_left != 0) wanted = 0xffff;
    if (wanted != s.facing_word) {
        s.facing_word = wanted;
        s.idle_ticks = 0;
    }
}

std::uint8_t state_from_input(State& s, const ProgramData& data) {
    int bits = (s.input_right & 1) << 4 | (s.input_left & 1) << 3 | (s.input_up & 1) << 2 | (s.input_down & 1) << 1 | (s.input_fire & 1);
    if (s.attack_lock != 0) bits = 0;
    std::uint8_t id = data.byte(wrap16(kInputToState + bits));
    s.move_input_copy = s.move_override;
    if (s.move_override >= 0x16) id = kForcedState;
    if (s.move_anim != id) {
        s.idle_ticks = 0;
        s.ground_anim = 0;
    }
    if (s.idle_ticks != 0xffff) ++s.idle_ticks;
    return id;
}

// cs:5a0f: the level's edges hold the player in.
void move_by_speed(State& s) {
    const int x = as_signed(wrap16(sar4(s.speed_x) + s.player_x));
    const int right_edge = as_signed(wrap16((s.records.w(0x8164) + 0x14) << 4));
    if (right_edge > x && x >= 8 && x < 0xff8) s.player_x = wrap16(x);
    s.player_y = wrap16(s.player_y + sar4(s.speed_y));
}

// cs:5a4a: the timers that run down each frame.
void run_down_timers(State& s) {
    s.weapon_charge = saturating_dec(s.weapon_charge);
    s.attack_lock = saturating_dec(s.attack_lock);
    s.shake_left = saturating_dec(s.shake_left);
    s.unused_timer = saturating_dec(s.unused_timer);
    s.dying = saturating_dec(s.dying);
    s.warp_ready = saturating_dec(s.warp_ready);
    s.letters_flash = saturating_dec(s.letters_flash);
    if (s.invincible_left != 0) --s.invincible_left;
}

// Spins until the key's held or not, as the original does with interrupts running.
bool wait_for_key(State& s, std::uint8_t key, bool held) {
    while (key_held(s, key) != held) {
        if (!s.wait_for_keys || !s.wait_for_keys()) return false;
    }
    return true;
}

// cs:6294: P pauses until it's been pressed again.
Step pause_on_key(State& s) {
    if (!key_held(s, kPauseKey)) return Step::Done;
    const bool resumed = wait_for_key(s, kPauseKey, false) && wait_for_key(s, kPauseKey, true) && wait_for_key(s, kPauseKey, false);
    return resumed ? Step::Done : not_written(s, 0x6294);
}

// cs:247b: Ctrl, Alt and W with nothing else held.
bool secret_keys_held(const State& s) {
    if (!key_held(s, kCtrlKey) || !key_held(s, kAltKey) || !key_held(s, kSecretKey)) return false;
    for (std::uint8_t key = 1; key < 0x7f; ++key) {
        if (key != kCtrlKey && key != kAltKey && key != kSecretKey && key_held(s, key)) return false;
    }
    return true;
}

}  // namespace

constexpr std::uint8_t kF4Key = 0x3e;  // what cs:0bbe takes, with fire

// cs:247b's call: cs:2505's screen, cs:0bbe's wait, and the level's colours back. With nothing to show it on, as in a gate, it stops.
Step show_credits(State& s, const ProgramData& data) {
    if (s.video == nullptr || !s.wait_for_keys) return not_written(s, 0x2505);
    draw_credits(s, data, *s.video);
    s.palette_now = text_colours(data);
    bool went_down = false;
    bool held = false;
    while (!went_down || held) {
        if (read_input(s) == Step::NotWritten) return Step::NotWritten;
        held = s.input_fire != 0 || key_held(s, kF4Key);
        went_down = went_down || held;
        if (!s.wait_for_keys()) return not_written(s, 0x2505);
    }
    TextPage(s, data, *s.video).clear();
    s.palette_now.clear();
    return Step::Done;
}

Step keys_before_moving(State& s, const ProgramData& data, bool& phase_over) {
    phase_over = true;
    if (s.dying == 0 && !s.cheat.spares() && key_held(s, kGiveUpKey)) {
        lose_life(s);
        --s.dying;
        return Step::Done;
    }
    if (key_held(s, kEndGameKey)) {
        s.demo_over = 1;
        return wait_for_key(s, kEndGameKey, false) ? Step::Done : not_written(s, 0x5888);
    }
    phase_over = false;
    if (secret_keys_held(s)) return show_credits(s, data);
    return pause_on_key(s);
}

Step player_phase(State& s, const ProgramData& data, core::MapView map) {
    s.weapon_frame = 0xffff;
    bool phase_over = false;
    if (keys_before_moving(s, data, phase_over) == Step::NotWritten) return Step::NotWritten;
    if (phase_over) return Step::Done;
    if (read_input(s) == Step::NotWritten) return Step::NotWritten;
    update_facing(s);
    const std::uint8_t id = state_from_input(s, data);
    const Step moved = s.has_glider != 0 ? glider_moves(s, data, id) : run_move_state(s, data, map, id);
    if (moved == Step::NotWritten) return Step::NotWritten;
    move_by_speed(s);
    if (collide_with_map(s, data, map) == Step::NotWritten) return Step::NotWritten;
    glider_sprite(s, data);
    run_down_timers(s);
    return Step::Done;
}

}  // namespace systems
