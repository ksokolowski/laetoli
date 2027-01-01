// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <array>
#include <cstdint>
#include <cstring>

namespace presentation {

// A key by its place on the keyboard, whatever the player's bound to it: so remapping can't lock anyone out of the menu that fixes it.
// The names are those a key_* setting holds. The codes are the keyboard's own scan codes, past 0x60 for those with none of their own.
struct PlacedKey {
    const char* name;
    std::uint8_t code;
};

inline constexpr std::array<PlacedKey, 96> kPlacedKeys{{
    {"Escape", 0x01}, {"1", 0x02}, {"2", 0x03}, {"3", 0x04}, {"4", 0x05}, {"5", 0x06}, {"6", 0x07}, {"7", 0x08}, {"8", 0x09}, {"9", 0x0a}, {"0", 0x0b}, {"-", 0x0c},
    {"=", 0x0d}, {"Backspace", 0x0e}, {"Tab", 0x0f}, {"Q", 0x10}, {"W", 0x11}, {"E", 0x12}, {"R", 0x13}, {"T", 0x14}, {"Y", 0x15}, {"U", 0x16}, {"I", 0x17}, {"O", 0x18},
    {"P", 0x19}, {"[", 0x1a}, {"]", 0x1b}, {"Return", 0x1c}, {"Left Ctrl", 0x1d}, {"A", 0x1e}, {"S", 0x1f}, {"D", 0x20}, {"F", 0x21}, {"G", 0x22}, {"H", 0x23}, {"J", 0x24},
    {"K", 0x25}, {"L", 0x26}, {";", 0x27}, {"'", 0x28}, {"`", 0x29}, {"Left Shift", 0x2a}, {"\\", 0x2b}, {"Z", 0x2c}, {"X", 0x2d}, {"C", 0x2e}, {"V", 0x2f}, {"B", 0x30},
    {"N", 0x31}, {"M", 0x32}, {",", 0x33}, {".", 0x34}, {"/", 0x35}, {"Right Shift", 0x36}, {"Left Alt", 0x38}, {"Space", 0x39}, {"CapsLock", 0x3a}, {"F1", 0x3b}, {"F2", 0x3c}, {"F3", 0x3d},
    {"F4", 0x3e}, {"F5", 0x3f}, {"F6", 0x40}, {"F7", 0x41}, {"F8", 0x42}, {"F9", 0x43}, {"F10", 0x44}, {"Home", 0x47}, {"Up", 0x48}, {"PageUp", 0x49}, {"Left", 0x4b}, {"Right", 0x4d},
    {"End", 0x4f}, {"Down", 0x50}, {"PageDown", 0x51}, {"Insert", 0x52}, {"Delete", 0x53}, {"F11", 0x57}, {"F12", 0x58}, {"Right Ctrl", 0x61}, {"Right Alt", 0x62}, {"Keypad Enter", 0x63},
    {"Keypad 0", 0x64}, {"Keypad 1", 0x65}, {"Keypad 2", 0x66}, {"Keypad 3", 0x67}, {"Keypad 4", 0x68}, {"Keypad 5", 0x69}, {"Keypad 6", 0x6a}, {"Keypad 7", 0x6b}, {"Keypad 8", 0x6c}, {"Keypad 9", 0x6d},
    {"Keypad -", 0x6e}, {"Keypad +", 0x6f}, {"Keypad .", 0x70}, {"Keypad *", 0x71},
}};

// Past here a code is ours, and no keyboard's.
inline constexpr std::uint8_t kFirstCodeOfOurs = 0x60;

// The menu's own keys.
inline constexpr std::uint8_t kPlacedEscape = 0x01, kPlacedBackspace = 0x0e, kPlacedReturn = 0x1c, kPlacedSpace = 0x39, kPlacedUp = 0x48, kPlacedLeft = 0x4b, kPlacedRight = 0x4d, kPlacedDown = 0x50, kPlacedDelete = 0x53;

// The code of a named key, or 0 for one that isn't here.
inline std::uint8_t placed_code(const char* name) {
    for (const PlacedKey& key : kPlacedKeys) {
        if (std::strcmp(key.name, name) == 0) return key.code;
    }
    return 0;
}

// The name of a code, or nullptr.
inline const char* placed_name(std::uint8_t code) {
    for (const PlacedKey& key : kPlacedKeys) {
        if (key.code == code) return key.name;
    }
    return nullptr;
}

}  // namespace presentation
