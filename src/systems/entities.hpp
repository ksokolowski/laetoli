// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "core/map.hpp"
#include "core/program_data.hpp"
#include "core/state.hpp"
#include "systems/step.hpp"

namespace systems {

// Where the kinds of entity lie, each 0x12 bytes: x, y, frame, then fields by kind.
namespace entity {
constexpr std::uint16_t kEnemies = 0x4fd0;
constexpr int kEnemyCount = 12;
constexpr std::uint16_t kPickups = 0x50a8;
constexpr int kPickupCount = 0x34;
constexpr std::uint16_t kEffects = 0x5450;
constexpr int kEffectCount = 0x10;
constexpr std::uint16_t kStride = 0x12;
constexpr std::uint16_t kX = 0, kY = 2, kFrame = 4, kFlags = 5, kSpeedX = 8, kSpeedY = 0xa, kAnim = 0xc, kMode = 0xe, kHealth = 0xf;
constexpr std::uint16_t kSpawn = 6;  // enemies: the record that made it
constexpr std::uint16_t kThrownSlots = 0x4f2e;
constexpr int kThrownCount = 4;
constexpr std::uint16_t kThrownSpeedX = 6, kThrownKind = 8, kThrownSpeedY = 0xe;  // thrown weapons
constexpr std::uint16_t kNone = 0xffff;
}  // namespace entity

// cs:39df: the second generator, for scatter and sparkle.
std::uint8_t scatter_random(core::Records& r);

// cs:8875: a score or effect popping up at x, y. A pickup that causes it passes itself, as its bonus record is cleared too.
void add_effect(core::State& s, const core::ProgramData& data, std::uint16_t x, std::uint16_t y, std::uint16_t kind, std::uint16_t from_pickup = 0);

constexpr std::uint16_t kLifeEffect = 0xe3;

// cs:65d6: a life, up to 99. It only goes above that from outside the game, and then the original patches its own code at cs:26fa.
Step gain_life(core::State& s);

// cs:8d1b: a burst of pickups, count of them, at the place held at ds:a336, of the kind held at ds:a33a.
void burst_pickups(core::State& s, int count, std::uint16_t speed_x, std::uint16_t speed_y);

// A cheat, with no routine of the original's: a pickup of this frame, thrown up over the player, by the way a burst does it. The frames are in kCheatPickups' order, as the menu lists them.
inline constexpr std::array<std::uint16_t, 14> kCheatPickups{0x6f, 0x2080, 0x20de, 0xe3, 0x42, 0xeb, 0x61, 0x115, 0x62, 0x63, 0x64, 0x65, 0x66, 0x67};
void spawn_cheat_pickup(core::State& s, std::uint16_t frame);
// A cheat: the level's colours start the other way, as its switches do it at cs:876c and cs:8790.
void switch_lights(core::State& s);

// The blocks of ds:8c8d with nothing on the screen to tell of them: bonus and gem, not walls, and not yet spent. Their map cells, row in the high byte. Finding 0020 has the classes.
std::vector<std::uint16_t> hidden_spots(const core::State& s);

// cs:88d7: the weapon against enemies and breakable tiles.
Step weapon_hits(core::State& s, const core::ProgramData& data, core::MapView map);
// cs:6822: what enemies do, and the spawning of new ones.
Step run_enemies(core::State& s, const core::ProgramData& data, core::MapView map);
// cs:60fe and cs:60df: pickups moving, and effects running down.
void run_pickups(core::State& s, const core::ProgramData& data, core::MapView map);
void run_thrown(core::State& s, const core::ProgramData& data);
void run_effects(core::State& s);
// cs:8295: the player against enemies and pickups.
Step player_contact(core::State& s, const core::ProgramData& data);
// cs:8922: bonuses on screen.
void list_bonuses(core::State& s);
// cs:8c72: an enemy dies. hitter_flags is the high byte of what hit it's frame, whose top bit is its facing.
void kill_enemy(core::State& s, const core::ProgramData& data, std::uint16_t enemy, std::uint8_t hitter_flags);

}  // namespace systems
