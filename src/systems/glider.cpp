// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski

#include "systems/glider.hpp"

#include "core/word.hpp"
#include "systems/player_motion.hpp"

namespace systems {
namespace {

using core::as_signed;
using core::ProgramData;
using core::State;
using core::wrap16;

constexpr std::uint16_t kPitch = 0x7b1a;  // how the wing's tilted, 0 to 6 with 3 level
constexpr std::uint16_t kWingFrames = 0x7b1b, kWingPlaces = 0x7b29;
constexpr std::uint8_t kLevelPitch = 3, kFullPitch = 6;
constexpr std::uint16_t kFacingBit = 0x8000;
constexpr std::uint16_t kFirstPitchedWing = 0x79;

std::uint16_t speed_across(const State& s) { return (s.speed_x & 0x8000) != 0 ? wrap16(-s.speed_x) : s.speed_x; }

int byte_signed(std::uint8_t v) { return v < 0x80 ? v : v - 0x100; }

// Up: true if it spent lift, and so is all this frame does.
bool climb(State& s) {
    core::Records& r = s.records;
    std::uint8_t pitch = r.b(kPitch);
    if (pitch != kFullPitch) {
        r.set_b(kPitch, ++pitch);
    } else if (as_signed(s.speed_y) > 0x10) {
        s.gliding |= 2;
    }
    if (r.b(kGliderLift) == 0) return false;
    r.set_b(kGliderLift, static_cast<std::uint8_t>(r.b(kGliderLift) - 1));
    if (pitch >= 4) s.speed_y = 0xffc0;
    return true;
}

// Down dives, and gathers lift by speed once it's steep.
void dive(State& s) {
    core::Records& r = s.records;
    std::uint8_t pitch = r.b(kPitch);
    if (pitch != 0) r.set_b(kPitch, --pitch);
    s.gliding |= 2;
    if (pitch > 1) return;
    const int step = core::sar4(s.speed_x);
    const int fast = step < 0 ? -step : step;
    if (r.b(kGliderLift) < static_cast<std::uint8_t>(fast * 5)) r.set_b(kGliderLift, static_cast<std::uint8_t>(r.b(kGliderLift) + fast));
}

// cs:5977
void steer(State& s) {
    if (s.input_up != 0 && climb(s)) return;
    if (s.input_down != 0) {
        dive(s);
    } else if (s.records.b(kGliderLift) != 0) {
        s.records.set_b(kGliderLift, static_cast<std::uint8_t>(s.records.b(kGliderLift) - 1));
    }
}

// The player's frame in flight, by speed and pitch.
void flying_frame(State& s) {
    std::uint16_t frame = 0x30;
    const std::uint16_t fast = speed_across(s);
    if (fast <= 0x40) frame = fast > 0x20 ? 0x31 : 0x32;
    const std::uint8_t tilt = s.records.b(kPitch);
    if (tilt < kLevelPitch) frame = static_cast<std::uint16_t>(0x33 - tilt);
    s.sprite_frame = static_cast<std::uint16_t>((s.sprite_frame & kFacingBit) | frame);
}

// With no key on it, the wing comes back to level.
void settle_pitch(State& s) {
    const std::uint8_t pitch = s.records.b(kPitch);
    if (s.input_up != 0 || s.input_down != 0 || pitch == kLevelPitch) return;
    s.records.set_b(kPitch, static_cast<std::uint8_t>(pitch < kLevelPitch ? pitch + 1 : pitch - 1));
}

void show_wing(State& s, const ProgramData& program, std::uint16_t at) {
    std::uint16_t wing = program.word(wrap16(at + 2));
    int across = byte_signed(program.byte(wrap16(at + 4)));
    if (wing >= kFirstPitchedWing) wing = program.word(wrap16(kWingFrames + s.records.b(kPitch) * 2));
    if ((s.sprite_frame & kFacingBit) != 0) {
        wing |= kFacingBit;
        across = -across;
    }
    if (s.glider_run > kGliderRunUp && (wing & 0xff) < kFirstPitchedWing) wing = wrap16(wing + 1);
    s.weapon_frame = wing;
    s.weapon_x = wrap16(s.player_x + across);
    s.weapon_y = wrap16(s.player_y + byte_signed(program.byte(wrap16(at + 5))));
}

}  // namespace

Step glider_moves(State& s, const ProgramData& program, std::uint8_t id) {
    s.gliding &= 1;
    if (s.gliding == 0) return run_glider_state(s, program, id);
    steer(s);
    return Step::Done;
}

void glider_sprite(State& s, const ProgramData& program) {
    if (s.has_glider == 0) return;
    if (s.gliding != 0) flying_frame(s);
    settle_pitch(s);
    const std::uint16_t player_frame = s.sprite_frame & 0x1fff;
    for (std::uint16_t at = kWingPlaces; program.word(at) != 0; at = wrap16(at + 6)) {
        if (program.word(at) == player_frame) {
            show_wing(s, program, at);
            return;
        }
    }
}

}  // namespace systems
