// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstdint>

#include "core/map.hpp"
#include "core/program_data.hpp"
#include "core/state.hpp"
#include "systems/step.hpp"

namespace systems {

// A record that makes an enemy, ds:8489 on, is variable length: its first byte is its length.
constexpr std::uint16_t kSpawnRecords = 0x8489;
constexpr std::uint16_t kRecordKind = 1, kRecordFrame = 2, kRecordState = 4, kRecordBaseFlags = 5, kRecordAge = 7, kRecordX = 9, kRecordY = 0xb;
constexpr std::uint16_t kShapeAt = 0x7f5e, kWallAt = 0x7e5e, kSlopeAt = 0x8e1d;
constexpr std::uint8_t kStateActive = 4;

// cs:6959 on: whichever records are near enough the view make their enemies.
Step spawn_enemies(core::State& s, const core::ProgramData& data, core::MapView map);

// cs:8022: whether a record at (x, y) is near enough the view for its enemy to come in. `s.spawn_view` widens the view to Enhanced's
// picture when the player asked for that; zero is the original's.
bool near_view(const core::State& s, std::uint16_t x, std::uint16_t y);

}  // namespace systems
