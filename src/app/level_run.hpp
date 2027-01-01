// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <memory>

#include "core/state.hpp"
#include "systems/level.hpp"
#include "systems/level_end.hpp"
#include "systems/life_lost.hpp"

namespace app {

// A level in play: its frames, a lost life, the tally and the wipe. What comes after it is the session's to do.
class LevelRun {
public:
    enum class Next { Page, Leave, GameOver, GameEnded, Stopped };

    explicit LevelRun(core::State& s) : s_(s) {}

    Next step(systems::Level& level);
    void clear();
    bool in_ending() const { return ending_ != nullptr; }
    const systems::LevelEnd* ending() const { return ending_.get(); }
    // Plain play: no life being lost, no summary, no wipe.
    bool idle() const { return ending_ == nullptr && life_ == nullptr && wipe_step_ < 0; }
    // How long this page stays up, if it's one that says, or 0 for what the timer's moved.
    double own_page_seconds(std::uint16_t ticks) const;
    // What's been spent on the way out, for the next level's timer, and it starts over.
    double take_seconds_spent();
    // A place in the music list to start now, once.
    int take_music();

private:
    Next step_ending();
    Next step_wipe();
    Next step_life();

    core::State& s_;
    std::unique_ptr<systems::LevelEnd> ending_;
    std::unique_ptr<systems::LifeLost> life_;
    int wipe_step_ = -1;  // cs:30c6, on the way out of a level with no tally
    double seconds_spent_ = 0.0;
    int music_ = -1;
};

}  // namespace app
