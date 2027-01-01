// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstdint>

#include "core/planar.hpp"
#include "core/program_data.hpp"
#include "core/state.hpp"

namespace systems {

// The front tile a map byte shows: a table in the level's own block, so it changes from level to level.
std::uint16_t front_tile_of(const core::ProgramData& data, std::uint16_t map_byte);

// cs:37f7: a front tile over the back page, at the map position (column in the low byte, row in the high). tile_pixels is the
// segment of the level's tiles. Its colour-0 pixels leave the screen alone. False if it fell outside the page.
bool draw_front_tile(const core::State& s, const core::ProgramData& data, const core::ProgramData& tile_pixels, core::Planar& vram,
                     std::uint16_t map_position, std::uint16_t map_byte);

// cs:3b88: a map tile at a VGA offset, from the copies of the tiles at cs:3ed6's place. Returns the next offset along.
// cs:8b90 and cs:6553: a changed tile, on the back copy, if it's in the view. True if it was.
bool draw_changed_tile(const core::State& s, const core::ProgramData& data, std::uint8_t tile, std::uint16_t cell);

std::uint16_t draw_map_tile(const core::State& s, const core::ProgramData& data, core::Planar& vram, std::uint8_t tile, std::uint16_t at);

// cs:4509: shows the back page and swaps the two. Returns the page now shown.
std::uint16_t flip_pages(core::State& s);

}  // namespace systems
