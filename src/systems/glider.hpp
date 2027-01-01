// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstdint>

#include "core/program_data.hpp"
#include "core/state.hpp"
#include "systems/step.hpp"

namespace systems {

// cs:596a: the player's moves while holding the hang glider.
Step glider_moves(core::State& s, const core::ProgramData& program, std::uint8_t id);
// cs:484e: the wing, in the weapon's slot, and the player's frame beneath it.
void glider_sprite(core::State& s, const core::ProgramData& program);

}  // namespace systems
