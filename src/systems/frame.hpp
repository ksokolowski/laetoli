// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include "core/map.hpp"
#include "core/program_data.hpp"
#include "core/state.hpp"
#include "systems/step.hpp"

namespace systems {

// One frame: the program's loop at cs:0214, as a list of phases. Only the ones written so far.
// cs:6772: a step of the level's colours towards dark or back, while one of its two flags is set.
void run_palette_effect(core::State& s, const core::ProgramData& data);

// cs:3922: the wind picks up by the level's schedule, and each frame moves its particles.
void run_wind(core::State& s, const core::ProgramData& data);

Step run_frame(core::State& s, const core::ProgramData& data, core::MapView map);

// For what stands in for the player's frames: cs:581e and the things that move themselves, then the view drawn and flipped.
Step run_things_without_player(core::State& s, const core::ProgramData& data, core::MapView map);
Step draw_view_and_flip(core::State& s, const core::ProgramData& data, core::MapView map);

// cs:0261: what's left of a frame once the level's end has been ruled out.
Step end_of_frame(core::State& s, const core::ProgramData& data);

}  // namespace systems
