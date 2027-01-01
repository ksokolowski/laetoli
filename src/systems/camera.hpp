// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include "core/map.hpp"
#include "core/program_data.hpp"
#include "core/state.hpp"

namespace systems {

// cs:5643: the camera follows the player, a frame's step at a time. settling is cs:5634: at a level's start, it moves in whole tiles.
void follow_player(core::State& s, const core::ProgramData& data, core::MapView map, bool settling = false);

// cs:3435 and cs:3414: a tile's move, if the level allows it.
bool scroll_right(core::State& s, const core::ProgramData& data, core::MapView map);
bool scroll_left(core::State& s, const core::ProgramData& data, core::MapView map);
// How many map columns from the first the camera can show now, by cs:3435's limit: the level's right edge, or the map's once the
// player's past it.
int columns_in_reach(const core::State& s);
// How many map rows from the first the camera can show: ds:2cf5, the map's height in rows, as cs:33ad stops at it.
int rows_in_reach(const core::ProgramData& data);

// cs:3363 and cs:33ad: step pixels at a time, a tile's worth moving a row.
bool scroll_up(core::State& s, const core::ProgramData& data, core::MapView map, std::uint8_t step);
bool scroll_down(core::State& s, const core::ProgramData& data, core::MapView map, std::uint8_t step);

}  // namespace systems
