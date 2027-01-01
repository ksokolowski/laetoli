// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include "core/map.hpp"
#include "core/program_data.hpp"
#include "core/state.hpp"

namespace systems {

// cs:41ca: the cells the level's walls will move, as loaded.
void save_rising_walls(core::State& s, core::MapView map);
// cs:52d2
void restore_rising_walls(const core::State& s, core::MapView map);
// cs:53f6
void check_rising_walls(core::State& s, const core::ProgramData& data, core::MapView map);

}  // namespace systems
