// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstdint>
#include <vector>

#include "core/map.hpp"
#include "core/program_data.hpp"
#include "core/state.hpp"
#include "systems/step.hpp"

namespace systems {

// A cheat's: where the level's warps are entered, as map places (the row above the column), for marking. cs:5326's table at ds:8367.
std::vector<std::uint16_t> warp_entries(const core::State& s);
// A cheat: the level left as by its way out, cs:882a's flag, to its summary or the next.
void finish_level(core::State& s);

// cs:52fe: a warp, on standing still at one.
Step check_warps(core::State& s, const core::ProgramData& data, core::MapView map);

}  // namespace systems
