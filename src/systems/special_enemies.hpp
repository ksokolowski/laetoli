// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include "core/map.hpp"
#include "core/program_data.hpp"
#include "core/state.hpp"

namespace systems {

// cs:682c: whichever a level has, each frame, before its enemies.
void run_special_enemy(core::State& s, const core::ProgramData& data, core::MapView map);
// cs:53a3: going through a warp in level 6 starts its fight over.
void start_tree_fight(core::State& s);

}  // namespace systems
