// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "app/level_run.hpp"

#include "core/timer.hpp"
#include "systems/draw_frame.hpp"
#include "systems/frame.hpp"

namespace app {
namespace {

constexpr double kRetraceSeconds = 1.0 / 70.086;
constexpr double kWipeStepSeconds = 2 * kRetraceSeconds;
constexpr int kEndingMusic = 0xf;  // cs:4ce1

}  // namespace

void LevelRun::clear() {
    ending_ = nullptr;
    life_ = nullptr;
    wipe_step_ = -1;
}

LevelRun::Next LevelRun::step_ending() {
    if (ending_->step()) {
        seconds_spent_ += ending_->page_seconds();
        return Next::Page;
    }
    if (s_.demo_mode == 1) {
        s_.stopped_at = 0x506c;
        return Next::Stopped;
    }
    ending_ = nullptr;
    return Next::Leave;
}

LevelRun::Next LevelRun::step_wipe() {
    if (wipe_step_ == systems::kWipeSteps) {
        wipe_step_ = -1;
        return Next::Leave;
    }
    systems::wipe_step(s_, wipe_step_++);
    seconds_spent_ += kWipeStepSeconds;
    return Next::Page;
}

LevelRun::Next LevelRun::step_life() {
    const systems::Step step = life_->step();
    if (step == systems::Step::LevelEnded) life_ = nullptr;
    if (step == systems::Step::GameOver) {
        life_ = nullptr;
        return Next::GameOver;
    }
    return step == systems::Step::NotWritten ? Next::Stopped : Next::Page;
}

LevelRun::Next LevelRun::step(systems::Level& level) {
    if (ending_ != nullptr) return step_ending();
    if (wipe_step_ >= 0) return step_wipe();
    if (life_ != nullptr) return step_life();
    const systems::Step step = systems::run_frame(s_, level.data(), level.map());
    switch (step) {
        case systems::Step::LevelEnded:
            ending_ = std::make_unique<systems::LevelEnd>(s_, level.tables());
            music_ = kEndingMusic;
            return Next::Page;
        case systems::Step::GameEnded: return Next::GameEnded;  // cs:5034
        case systems::Step::LevelLeft:
            wipe_step_ = 0;
            return Next::Page;
        case systems::Step::LifeLost:
            life_ = std::make_unique<systems::LifeLost>(s_, level.tables(), level.map());
            return Next::Page;
        case systems::Step::NotWritten: return Next::Stopped;
        default: return Next::Page;
    }
}

double LevelRun::own_page_seconds(std::uint16_t ticks) const {
    if (wipe_step_ >= 0) return kWipeStepSeconds;
    if (ending_ != nullptr && ticks == 0) return ending_->page_seconds();
    if (life_ != nullptr && life_->page_seconds() != 0.0) return life_->page_seconds();
    return 0.0;
}

double LevelRun::take_seconds_spent() {
    const double spent = seconds_spent_;
    seconds_spent_ = 0.0;
    return spent;
}

int LevelRun::take_music() {
    const int place = music_;
    music_ = -1;
    return place;
}

}  // namespace app
