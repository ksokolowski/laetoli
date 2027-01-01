// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstdint>

#include "core/map.hpp"
#include "core/places.hpp"
#include "core/program_data.hpp"
#include "core/state.hpp"
#include "systems/player_tiles.hpp"
#include "systems/step.hpp"

namespace systems {

// What the player's and the weapon's contacts share, across contact.cpp, breakable_blocks.cpp and pickups_taken.cpp.
constexpr std::uint16_t kEnergy = core::place::kEnergy;
constexpr std::uint16_t kBurstX = 0xa336, kBurstY = 0xa338, kBurstKind = 0xa33a, kLastEffect = 0xa33e;

// What strikes: the weapon's slot lies in the state, and thrown ones in the records, 0x12 bytes each.
constexpr std::uint16_t kWeaponSlot = 0x4f0a;
std::uint16_t hitter_frame(const core::State& s, std::uint16_t slot);
SpriteBox hitter_box(const core::State& s, std::uint16_t slot);
void take_hitter(core::State& s, std::uint16_t slot);

// cs:8c13
std::uint16_t random_gem(core::Records& r);
// cs:94f3: four gems in a fan, from the place held at ds:a336.
void burst_of_gems(core::State& s);
// cs:899e. Sets hit if it struck one.
Step weapon_on_breakables(core::State& s, const core::ProgramData& data, core::MapView map, std::uint16_t hitter, bool& hit);
// The chain at cs:8442. Sets ended if the whole routine stops here, as a full energy does.
Step take_pickup(core::State& s, const core::ProgramData& data, std::uint16_t pickup, std::uint16_t raw_kind, bool& ended);
// Those that a contact passes over.
bool is_scenery_pickup(std::uint16_t kind);

}  // namespace systems
