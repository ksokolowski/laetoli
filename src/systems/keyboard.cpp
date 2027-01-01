// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "core/places.hpp"
#include "systems/keyboard.hpp"

namespace systems {
namespace {

constexpr std::uint16_t kKeyTable = core::place::kKeyTable;
constexpr std::uint8_t kEscape = 1;
constexpr std::uint8_t kSoundSwitch = 0x3d;
constexpr std::uint16_t kLeaving = 0x2877;  // cs:1850 sets it on the way out, and a second Esc is then an ordinary key

}  // namespace

bool key_event(core::State& s, std::uint8_t scancode) {
    s.any_key = scancode;
    if (scancode == kSoundSwitch && s.sound_toggle) s.sound_toggle();
    if (scancode == kEscape && s.records.b(kLeaving) == 0) return false;
    const auto key = static_cast<std::uint16_t>(kKeyTable + (scancode & ~kScanRelease));
    s.records.set_b(key, (scancode & kScanRelease) != 0 ? 0 : 0xff);
    return true;
}

bool key_held(const core::State& s, std::uint8_t scancode) { return s.records.b(static_cast<std::uint16_t>(kKeyTable + scancode)) != 0; }

}  // namespace systems
