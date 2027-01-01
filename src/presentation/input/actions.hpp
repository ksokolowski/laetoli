// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <SDL.h>

#include <array>
#include <cstdint>
#include <map>
#include <string>

namespace presentation {

// The player's keys, from the key_* settings.
class KeyBindings {
public:
    // A setting with no real key in it keeps the action's defaults, with a warning.
    explicit KeyBindings(const std::map<std::string, std::string>& settings);

    // The code a key sends to the game, or kNoAction.
    std::uint8_t code_of(SDL_Scancode key) const;

private:
    std::array<std::uint8_t, SDL_NUM_SCANCODES> codes_{};
};

}  // namespace presentation
