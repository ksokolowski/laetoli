// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstdint>

namespace systems::layout {

// Where cs:3ed6 places a level, and where the drawing routines find it.
constexpr std::uint16_t kTileMasks = 0x2df8;   // data segment, cs:4232
constexpr std::uint16_t kTileKinds = 0x4df8;   // data segment, cs:4232
constexpr std::uint16_t kTileCopies = 0x5e80;  // VGA memory, cs:4316
constexpr std::uint16_t kBackdrop = 0x7e80;    // VGA memory, cs:4015
constexpr std::uint16_t kDrawTarget = 0x3f40;  // VGA memory, cs:3b77

constexpr std::uint16_t kRowBytes = 0x28;
constexpr int kTileRows = 16;
constexpr std::uint16_t kTilePlaneBytes = 0x20;

constexpr std::uint8_t kKindPlain = 0;
constexpr std::uint8_t kKindBehindOnly = 1;
constexpr std::uint8_t kFirstMaskedKind = 2;

}  // namespace systems::layout
