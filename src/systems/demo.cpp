// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "systems/demo.hpp"

#include <array>
#include <initializer_list>

#include "core/places.hpp"
#include "core/word.hpp"
#include "systems/keyboard.hpp"

namespace systems {
namespace {

constexpr std::uint16_t kRecording = 0x3f;  // cs:0df1, filled at start-up
constexpr std::uint16_t kEndMarker = 0x55aa;
constexpr std::uint16_t kRecordingLimit = 0x7fc;  // cs:0f0e: the last words hold the level and its variant
constexpr std::uint8_t kLongestHold = 0xff;

// cs:0ea4: the keys for each input.
constexpr std::array<std::uint8_t, 4> kUpKeys{0x48, 0x7c, 0x29, 0x10};
constexpr std::array<std::uint8_t, 4> kDownKeys{0x50, 0x7b, 0x4a, 0x1e};
constexpr std::array<std::uint8_t, 4> kRightKeys{0x4d, 0x79, 0x4e, 0x27};
constexpr std::array<std::uint8_t, 4> kLeftKeys{0x4b, 0x7a, 0x2b, 0x26};
constexpr std::array<std::uint8_t, 4> kFireKeys{0x1c, 0x39, 0x74, 0x57};
constexpr std::uint8_t kCentreKey = 0x4c;

std::uint8_t bit(std::uint8_t bits, int n) { return (bits >> n) & 1; }

void play_recording(core::State& s) {
    if (s.any_key != 0) s.demo_over = 1;
    if (s.demo_position == 0 || s.demo_hold == 0) {
        const std::uint16_t word = s.records.w(core::wrap16(kRecording + s.demo_position));
        if (word == kEndMarker) s.demo_over = 1;
        s.demo_position = core::wrap16(s.demo_position + 2);
        s.demo_bits = static_cast<std::uint8_t>(word);
        s.demo_hold = static_cast<std::uint8_t>(word >> 8);
    } else {
        --s.demo_hold;
    }
    s.input_left = bit(s.demo_bits, 0);
    s.input_right = bit(s.demo_bits, 1);
    s.input_up = bit(s.demo_bits, 2);
    s.input_down = bit(s.demo_bits, 3);
    s.input_fire = bit(s.demo_bits, 4);
    s.input_centre = bit(s.demo_bits, 5);
}

// cs:0d6b gives up with no joystick, which start-up marks, or when ds:27d9 says not to look.
bool joystick_there(const core::State& s) { return (s.records.b(0x27e4) & 0x80) == 0 && s.records.b(0x27d9) == 0; }

std::uint8_t any_held(const core::State& s, const std::array<std::uint8_t, 4>& keys) {
    for (const std::uint8_t key : keys) {
        if (key_held(s, key)) return 0xff;
    }
    return 0;
}

void read_keys(core::State& s) {
    s.input_up = any_held(s, kUpKeys);
    s.input_down = any_held(s, kDownKeys);
    s.input_right = any_held(s, kRightKeys);
    s.input_left = any_held(s, kLeftKeys);
    s.input_fire = any_held(s, kFireKeys);
    s.input_centre = key_held(s, kCentreKey) ? 0xff : 0;
}

// cs:0f0e: the same inputs add to the last word's hold, until it's full.
void record_inputs(core::State& s) {
    const std::uint16_t position = s.demo_position;
    if (position >= kRecordingLimit) return;
    std::uint8_t bits = 0;
    for (const std::uint8_t input : {s.input_centre, s.input_fire, s.input_down, s.input_up, s.input_right, s.input_left}) bits = static_cast<std::uint8_t>(bits << 1 | (input & 1));
    core::Records& r = s.records;
    const auto at = static_cast<std::uint16_t>(kRecording + position);
    if (position == 0) {
        r.set_b(0x83e, r.b(core::place::kLevelNumber));  // the level, for the replay
    } else if (r.b(static_cast<std::uint16_t>(at - 2)) == bits && r.b(static_cast<std::uint16_t>(at - 1)) != kLongestHold) {
        r.set_b(static_cast<std::uint16_t>(at - 1), static_cast<std::uint8_t>(r.b(static_cast<std::uint16_t>(at - 1)) + 1));
        return;
    }
    r.set_b(at, bits);
    r.set_b(static_cast<std::uint16_t>(at + 1), 0);
    s.demo_position = static_cast<std::uint16_t>(position + 2);
}

}  // namespace

Step read_input(core::State& s) {
    if (s.demo_mode != 0) play_recording(s);
    if (s.demo_mode == 1) return Step::Done;
    if (joystick_there(s)) return not_written(s, 0x0d6b);
    read_keys(s);
    record_inputs(s);
    return Step::Done;
}

}  // namespace systems
