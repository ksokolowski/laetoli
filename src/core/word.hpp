// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstdint>

namespace core {

// The program's arithmetic is 16-bit and wraps. These say where that matters.
constexpr std::uint16_t wrap16(int v) { return static_cast<std::uint16_t>(v & 0xffff); }
constexpr std::int16_t as_signed(std::uint16_t v) { return static_cast<std::int16_t>(v); }
constexpr int signed_byte(std::uint8_t v) { return v < 0x80 ? v : v - 0x100; }
constexpr int sar4(std::uint16_t v) { return as_signed(v) >> 4; }
constexpr std::uint8_t saturating_dec(std::uint8_t v) { return v == 0 ? std::uint8_t{0} : static_cast<std::uint8_t>(v - 1); }
constexpr std::uint8_t saturating_inc(std::uint8_t v) { return v == 0xff ? std::uint8_t{0xff} : static_cast<std::uint8_t>(v + 1); }

constexpr std::uint8_t rotate_left8(std::uint8_t v, int by) { return static_cast<std::uint8_t>(v << by | v >> (8 - by)); }
constexpr std::uint16_t rotate_left16(std::uint16_t v, int by) { return static_cast<std::uint16_t>(v << by | v >> (16 - by)); }

}  // namespace core
