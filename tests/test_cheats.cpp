// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include <vector>

#include "core/state.hpp"
#include "doctest.h"
#include "systems/boss.hpp"
#include "systems/entities.hpp"
#include "systems/life_lost.hpp"
#include "systems/warps.hpp"
#include "core/places.hpp"

namespace {
constexpr std::uint16_t kEnergy = 0x27d6;
constexpr std::uint16_t kLives = 0x27d8;

core::State with_two_lives(core::God god) {
    core::State s;
    s.records.set_b(kEnergy, 3);
    s.records.set_b(kLives, 2);
    s.cheat.god = god;
    return s;
}
}  // namespace

TEST_CASE("cheats: a life goes without god mode") {
    core::State s = with_two_lives(core::God::Off);
    systems::lose_life(s);
    CHECK(s.records.b(kLives) == 1);
    CHECK(s.dying == 2);
    CHECK(s.cheat.blink_left == 0);
}

TEST_CASE("cheats: either god mode stops a hazard, and the player blinks") {
    for (const core::God god : {core::God::NoDamage, core::God::Untouchable}) {
        core::State s = with_two_lives(god);
        systems::lose_life(s);
        CHECK(s.records.b(kLives) == 2);
        CHECK(s.dying == 0);
        CHECK(s.cheat.blink_left == core::Cheats::kBlinkPages);
    }
}

TEST_CASE("cheats: a fall costs a life in god mode too") {
    for (const core::God god : {core::God::Off, core::God::NoDamage, core::God::Untouchable}) {
        core::State s = with_two_lives(god);
        systems::fall_out_of_level(s);
        CHECK(s.records.b(kLives) == 1);
        CHECK(s.dying == 2);
    }
}

TEST_CASE("cheats: with endless lives a life lost isn't counted, and the last one doesn't end the game") {
    core::State s = with_two_lives(core::God::Off);
    s.cheat.endless_lives = true;
    systems::lose_life(s);
    CHECK(s.records.b(kLives) == 2);
    CHECK(s.dying == 2);
    s.dying = 0;
    s.records.set_b(kLives, 0);
    systems::fall_out_of_level(s);
    CHECK(s.demo_over == 0);
    CHECK(s.dying == 2);
}

TEST_CASE("cheats: only untouchable passes a blow over") {
    core::State s = with_two_lives(core::God::NoDamage);
    CHECK_FALSE(s.cheat.passes_over());
    CHECK(s.cheat.blink_left == 0);
    s.cheat.god = core::God::Untouchable;
    CHECK(s.cheat.passes_over());
    CHECK(s.cheat.blink_left == core::Cheats::kBlinkPages);
}

TEST_CASE("cheats: a boss's blow costs nothing in god mode") {
    core::State s = with_two_lives(core::God::NoDamage);
    s.records.set_b(0x6bc9, 0);
    systems::lose_energy_to_boss(s);
    CHECK(s.records.b(kEnergy) == 3);
    CHECK(s.records.b(0x6bc9) == 0);
}

TEST_CASE("cheats: the lights switched go out, and switched again come back") {
    constexpr std::uint16_t kGoingDark = 0x6c01, kGoingLight = 0x6c02, kIsDark = 0x6c04;
    core::State s;
    systems::switch_lights(s);
    CHECK(s.records.b(kGoingDark) == 1);
    CHECK(s.records.b(kGoingLight) == 0);
    CHECK(s.records.b(kIsDark) == 1);
    systems::switch_lights(s);
    CHECK(s.records.b(kGoingDark) == 0);
    CHECK(s.records.b(kGoingLight) == 1);
    CHECK(s.records.b(kIsDark) == 0);
}

TEST_CASE("cheats: the last blow, only with a boss about") {
    core::State s;
    s.records.set_b(systems::kBossKind, 1);
    systems::beat_boss(s);
    CHECK(s.records.b(systems::kBossKind) == 6);
    s.records.set_b(systems::kBossKind, systems::kNoBoss);
    systems::beat_boss(s);
    CHECK(s.records.b(systems::kBossKind) == systems::kNoBoss);
}

TEST_CASE("cheats: a spawned pickup goes in the first free slot, over the player") {
    core::State s;
    for (std::uint16_t p = systems::entity::kPickups; p < 0x52e8; p = static_cast<std::uint16_t>(p + systems::entity::kStride)) s.records.set_w(static_cast<std::uint16_t>(p + systems::entity::kFrame), systems::entity::kNone);
    s.player_x = 0x100;
    s.player_y = 0x80;
    systems::spawn_cheat_pickup(s, 0x6f);
    const std::uint16_t first = systems::entity::kPickups;
    CHECK(s.records.w(static_cast<std::uint16_t>(first + systems::entity::kFrame)) == 0x6f);
    CHECK(s.records.w(first) == 0x100);
    CHECK(s.records.w(static_cast<std::uint16_t>(first + systems::entity::kY)) == 0x60);
}

TEST_CASE("cheats: hidden spots are bonus and gem blocks, not walls or what's spent") {
    constexpr std::uint16_t kBlocks = 0x8c8d;
    core::State s;
    const auto put = [&](int i, std::uint8_t count, std::uint16_t at) {
        const auto b = static_cast<std::uint16_t>(kBlocks + i * 5);
        s.records.set_b(static_cast<std::uint16_t>(b + 2), count);
        s.records.set_w(static_cast<std::uint16_t>(b + 3), at);
    };
    for (int i = 0; i < 0x50; ++i) put(i, 0, 0xffff);
    put(0, 0x83, 0x0101);  // bonus
    put(1, 0x42, 0x0202);  // wall
    put(2, 0x05, 0x0303);  // gems
    put(3, 0x83, 0xffff);  // spent
    put(4, 0x00, 0x0404);  // no gems left
    const std::vector<std::uint16_t> spots = systems::hidden_spots(s);
    CHECK(spots == std::vector<std::uint16_t>{0x0101, 0x0303});
}

TEST_CASE("cheats: finishing the level sets the way out's flag") {
    core::State s;
    systems::finish_level(s);
    CHECK(s.records.b(core::place::kLevelExit) == 1);
}

TEST_CASE("cheats: a level's warps are where they're entered, and an empty row isn't one") {
    constexpr std::uint16_t kWarps = 0x8367;
    core::State s;
    for (int i = 0; i < 0x14; ++i) s.records.set_w(static_cast<std::uint16_t>(kWarps + i * 7), 0xffff);
    s.records.set_w(kWarps, 0x2725);
    s.records.set_w(kWarps + 7, 0);
    s.records.set_w(kWarps + 14, 0x0836);
    CHECK(systems::warp_entries(s) == std::vector<std::uint16_t>{0x2725, 0x0836});
}
