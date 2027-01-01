// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstdint>

#include "core/state.hpp"

namespace systems {

constexpr std::uint8_t kScanRelease = 0x80;

// cs:1823, for a code from the keyboard: a make code, or with kScanRelease its break code. False if it leaves the program, as Esc does.
// F3's sound switch at cs:1976 comes with sound.
bool key_event(core::State& s, std::uint8_t scancode);

bool key_held(const core::State& s, std::uint8_t scancode);

}  // namespace systems
