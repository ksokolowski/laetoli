// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include "core/map.hpp"
#include "core/program_data.hpp"
#include "core/state.hpp"
#include "systems/step.hpp"

namespace systems {

// cs:5864: the keys that act before the player moves. phase_over if the phase ends with them.
Step keys_before_moving(core::State& s, const core::ProgramData& data, bool& phase_over);

// cs:5850: input, the movement state, the move, and the map.
Step player_phase(core::State& s, const core::ProgramData& data, core::MapView map);

}  // namespace systems
