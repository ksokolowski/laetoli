// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstdint>

#include "core/map.hpp"
#include "core/program_data.hpp"
#include "core/state.hpp"

namespace systems {

constexpr std::uint16_t kBossKind = 0x91fe;
constexpr std::uint8_t kNoBoss = 0xff;

// cs:70d7: a boss's frame, while ds:91fe says there is one.
void run_boss(core::State& s, const core::ProgramData& data, core::MapView map);
// cs:7585: the bar, and with any of it showing, the fight's music.
void show_boss_bar(core::State& s, int pieces);
// cs:824d: a blow's energy, with bones.
void lose_energy_to_boss(core::State& s);
// A cheat: as if the last blow had just landed.
void beat_boss(core::State& s);

}  // namespace systems
