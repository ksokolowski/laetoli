// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include "core/map.hpp"
#include "core/program_data.hpp"
#include "core/state.hpp"
#include "systems/step.hpp"

namespace systems {

// cs:65b3: a life goes, or the game with none left. The frame's end at cs:4c99 acts on it.
void lose_life(core::State& s);
// The same, for leaving the level by the bottom or the sides.
void fall_out_of_level(core::State& s);

// What a lost life does, from cs:509d: the player flies up and falls away, the view's wiped, and the level starts over at the
// checkpoint, keeping what's been eaten and broken (cs:4f83). Each step runs up to the next change on screen.
class LifeLost {
public:
    LifeLost(core::State& s, const core::ProgramData& data, core::MapView map);

    // Done with more to come, LevelEnded once it's over and the next frame's the loop's, and NotWritten with no life left or
    // from the demo: both go to cs:506c.
    Step step();
    // Whether the step's page came by a flip, rather than a change to the page already shown.
    bool flipped() const { return flipped_; }
    double page_seconds() const { return page_seconds_; }

private:
    enum class Phase { Rise, Wipe, Restart, Reveal };

    Step rise_step();
    void wipe_step();
    Step restart();
    void reveal_step();

    core::State& s_;
    const core::ProgramData& data_;
    core::MapView map_;
    Phase phase_ = Phase::Rise;
    int count_ = 0;
    bool flipped_ = false;
    double page_seconds_ = 0.0;
};

}  // namespace systems
