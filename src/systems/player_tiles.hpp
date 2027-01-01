// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include "core/map.hpp"
#include "core/program_data.hpp"
#include "core/state.hpp"
#include "systems/step.hpp"

namespace systems {

struct SpriteBox {
    std::uint16_t x;
    std::uint16_t y;
    std::uint16_t frame;
    bool is_player;
};

// cs:8d7b: do two sprites overlap? Notes a contact from above, at ds:a330.
bool sprites_overlap(core::State& s, const core::ProgramData& data, SpriteBox a, SpriteBox b);

// cs:64df
void on_solid_ground(core::State& s);

// cs:5a96: the player against the map, after moving.
Step collide_with_map(core::State& s, const core::ProgramData& data, core::MapView map);

}  // namespace systems
