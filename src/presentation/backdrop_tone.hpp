// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstdint>
#include <vector>

#include "systems/backdrop_fill.hpp"

namespace presentation {

// Tones the made-up part of an RGBA backdrop `width` by `height`, the game's backdrop at (left, top), 320 by the recipe's rows of it, as the
// recipe's tones say: a corner takes the tone above or below, then the one beside. Alpha is left as it is.
void tone_backdrop(std::vector<std::uint8_t>& rgba, int width, int height, int left, int top, const systems::FillRecipe& recipe, const std::vector<std::uint8_t>& palette);

}  // namespace presentation
