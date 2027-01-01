// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstdint>

namespace core::place {

// Where the program keeps what several systems share, by data segment offset.
constexpr std::uint16_t kEnergy = 0x27d6;
constexpr std::uint16_t kLives = 0x27d8;
constexpr std::uint16_t kKeyTable = 0x27f4;
constexpr std::uint16_t kLevelNumber = 0x2d8a;
constexpr std::uint16_t kBackdropLetters = 0x2d96;  // cs:3f01: a level's backdrop file's last character, by the level's index
constexpr std::uint16_t kPaletteGoingDark = 0x6c01;
constexpr std::uint16_t kPaletteGoingLight = 0x6c02;
constexpr std::uint16_t kPaletteStep = 0x6c03;
constexpr std::uint16_t kPaletteIsDark = 0x6c04;
constexpr std::uint16_t kLevelExit = 0x6be6;
constexpr std::uint16_t kBlocksPlaced = 0x2a74;  // what the tally counts against: cs:3ed6 clears or keeps them
constexpr std::uint16_t kBlocksGone = 0x2a76;
constexpr std::uint16_t kFoodPlaced = 0x2a78;
constexpr std::uint16_t kFoodTaken = 0x2a7a;
constexpr std::uint16_t kDifficulty = 0xb198;  // 1 is Expert, which adds the records with a kind's top bit

}  // namespace core::place
