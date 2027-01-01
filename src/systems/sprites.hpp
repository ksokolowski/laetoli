// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include "core/map.hpp"
#include "core/program_data.hpp"
#include "core/state.hpp"

namespace systems {

// cs:26fa's effect on the game: for every sprite slot, its timer runs down, and it's marked as on screen or not, which enemies and
// pickups then read. The drawing itself isn't written yet.
void mark_sprites(core::State& s, const core::ProgramData& data);
// A bonus bobs only while the game lists it (cs:6114), so one past the view stands still. For the wider picture: how far from where
// it stopped it would be, `steps` of the bob on from the count it stopped at. The game's own bytes aren't touched.
inline constexpr int kBobSteps = 7;
int margin_bob_offset(std::uint8_t count, int steps);

// cs:3668, cs:35a1 and cs:4b8e: what animating tiles, redrawing the view and drawing chains leave behind.
void animate_tiles(core::State& s, const core::ProgramData& data, core::MapView map);
struct SlotPlace {
    std::uint16_t x, y, frame;
};
SlotPlace slot_place(core::State& s, std::uint16_t at);

// cs:316f: everything but the player and the weapon goes.
void clear_sprites_after_player(core::State& s);

void redraw_view(core::State& s, const core::ProgramData& data, core::MapView map);
void draw_chains(core::State& s, const core::ProgramData& data);

}  // namespace systems
