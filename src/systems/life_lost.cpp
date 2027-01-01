// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "systems/life_lost.hpp"

#include <array>

#include "core/places.hpp"
#include "core/timer.hpp"
#include "core/video.hpp"
#include "core/word.hpp"
#include "systems/draw_frame.hpp"
#include "systems/frame.hpp"
#include "systems/level.hpp"

namespace systems {
namespace {

using core::Records;
using core::State;
using core::wrap16;

constexpr int kRiseFlips = 0x3c;
constexpr double kRetraceSeconds = 1.0 / 70.086;  // mode 0Dh's refresh, and cs:30c6 and cs:3054 wait for two to a step
constexpr int kRiseTicks = kRiseFlips * core::kTicksPerFrame;
constexpr int kUsualRestartTicks = 58;  // the wipes wait on the retrace rather than the timer, so the capture's sets the gates'

constexpr int kFoodRecords = 0x46;
constexpr std::uint16_t kFood = 0x8f1d;
constexpr std::uint16_t kFoodKept = 0x6c12;
constexpr int kBreakables = 0x50;
constexpr std::uint16_t kBreakable = 0x8c8d;
constexpr std::uint16_t kBreakableKept = 0xa2a8;

std::uint16_t food_kind_at(int i) { return static_cast<std::uint16_t>(kFood + i * 7 + 4); }
std::uint16_t breakable_cell_at(int i) { return static_cast<std::uint16_t>(kBreakable + i * 5 + 3); }

// cs:4f83: what's been eaten and broken, to outlast the level's restart.
void keep_what_changed(Records& r) {
    for (int i = 0; i < kFoodRecords; ++i) r.set_w(static_cast<std::uint16_t>(kFoodKept + i * 2), r.w(food_kind_at(i)));
    r.set_w(static_cast<std::uint16_t>(kFoodKept + kFoodRecords * 2), 0x55aa);
    for (int i = 0; i < kBreakables; ++i) r.set_b(static_cast<std::uint16_t>(kBreakableKept + i), r.w(breakable_cell_at(i)) != 0xffff ? 1 : 0);
}

// cs:4fda. These kinds come back with the level, whatever became of them.
bool always_comes_back(std::uint16_t kind) {
    constexpr std::array<std::uint8_t, 7> kKinds{0xd, 0x2c, 0x41, 0xa9, 0xaa, 0xb6, 0xe0};
    const auto low = static_cast<std::uint8_t>(kind - 0x35);
    for (const std::uint8_t k : kKinds) {
        if (k == low) return true;
    }
    return false;
}

void restore_what_changed(Records& r) {
    for (int i = 0; i < kFoodRecords; ++i) {
        const std::uint16_t at = food_kind_at(i);
        if (!always_comes_back(r.w(at))) r.set_w(at, r.w(static_cast<std::uint16_t>(kFoodKept + i * 2)));
    }
    for (int i = 0; i < kBreakables; ++i) {
        if (r.b(static_cast<std::uint16_t>(kBreakableKept + i)) == 0) r.set_w(breakable_cell_at(i), 0xffff);
    }
    clear_tally_counts(r);
}

}  // namespace

void lose_life(State& s) {
    if (s.dying != 0) return;
    if (s.cheat.spares()) {
        s.cheat.blink();
        return;
    }
    fall_out_of_level(s);
}

void fall_out_of_level(State& s) {
    if (s.dying != 0) return;
    if (!s.cheat.endless_lives) {
        if (s.records.b(core::place::kLives) == 0) {
            s.demo_over = 1;
            return;
        }
        s.records.set_b(core::place::kLives, static_cast<std::uint8_t>(s.records.b(core::place::kLives) - 1));
    }
    s.records.set_b(core::place::kEnergy, 0);
    s.dying = 2;
}

LifeLost::LifeLost(State& s, const core::ProgramData& data, core::MapView map) : s_(s), data_(data), map_(map) {
    s.move_override = 0;
    s.sprite_frame = 0x21;
    s.speed_y = 0xf;
    const auto middle = static_cast<std::uint16_t>((s.camera_col + 0xa) << 4);
    s.speed_x = s.player_x < middle ? 5 : static_cast<std::uint16_t>(-5);
}

// cs:50de
Step LifeLost::rise_step() {
    State& s = s_;
    s.weapon_frame = 0xffff;
    if (run_things_without_player(s, data_, map_) == Step::NotWritten) return Step::NotWritten;
    if (draw_view_and_flip(s, data_, map_) == Step::NotWritten) return Step::NotWritten;
    s.player_x = wrap16(s.player_x + s.speed_x);
    const int speed = core::as_signed(s.speed_y) - 1;
    s.speed_y = wrap16(speed < -0x10 ? -0x10 : speed);
    s.player_y = wrap16(s.player_y - s.speed_y);
    flipped_ = true;
    page_seconds_ = 0.0;
    if (++count_ == kRiseFlips) {
        phase_ = Phase::Wipe;
        count_ = 0;
    }
    return Step::Done;
}

void LifeLost::wipe_step() {
    systems::wipe_step(s_, count_);
    flipped_ = false;
    page_seconds_ = 2 * kRetraceSeconds;
    if (++count_ == kWipeSteps) {
        phase_ = Phase::Restart;
        count_ = 0;
    }
}

// cs:4f6c, once it's flown away.
Step LifeLost::restart() {
    State& s = s_;
    if (s.demo_mode != 0) return not_written(s, 0x506c);
    if (s.demo_over != 0) return Step::GameOver;
    keep_what_changed(s.records);
    restart_level(s, data_, map_);
    const int ticks = s.next_warp_ticks != 0 ? s.next_warp_ticks - kRiseTicks - core::kTicksPerFrame : kUsualRestartTicks;
    core::advance_timer(s, ticks);
    flipped_ = false;
    page_seconds_ = kWipeSteps * 2 * kRetraceSeconds;  // cs:3af2 wipes the black page again
    phase_ = Phase::Reveal;
    return Step::Done;
}

// cs:3054
void LifeLost::reveal_step() {
    State& s = s_;
    if (s.video != nullptr) reveal_columns(s, *s.video, count_);
    flipped_ = false;
    page_seconds_ = 2 * kRetraceSeconds;
    ++count_;
}

Step LifeLost::step() {
    switch (phase_) {
        case Phase::Rise: return rise_step();
        case Phase::Wipe: wipe_step(); return Step::Done;
        case Phase::Restart: return restart();
        case Phase::Reveal: break;
    }
    if (count_ < kRevealSteps) {
        reveal_step();
        return Step::Done;
    }
    restore_what_changed(s_.records);
    if (end_of_frame(s_, data_) == Step::NotWritten) return Step::NotWritten;
    flipped_ = true;
    page_seconds_ = 0.0;
    return Step::LevelEnded;
}

}  // namespace systems
