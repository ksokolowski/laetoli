// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstdint>
#include <vector>

#include "presentation/picture.hpp"

namespace presentation {

// A byte `by` of the way from one value to another, stopping there: how the game's colours go dark and come back, a step a page.
inline std::uint8_t walked(std::uint8_t from, std::uint8_t to, int by) {
    const int apart = static_cast<int>(to) - static_cast<int>(from);
    if (apart > by) return static_cast<std::uint8_t>(from + by);
    if (apart < -by) return static_cast<std::uint8_t>(from - by);
    return to;
}

// A picture between two of the same scene, one in the colours a walk starts from and one in those it ends at: each byte `by` of the
// way. Where both are a colour of their palette, as most of an upscaled picture is, that's the colour the palette has on the way.
void walk_colours(const Picture& from, const Picture& to, int by, Picture& out);

// The same with no picture in the colours the walk ends at: each pixel is taken as a colour of `from`, or the two it's nearest a
// blend of, and goes towards what those become in `to` (palettes of 6 bits a colour). Right where a pixel is a palette colour, and
// where the scaler would blend the same two the same way in `to`.
// For the first steps of a walk, while the picture it ends at is still being made.
void walk_by_palette(const Picture& picture, const std::vector<std::uint8_t>& from, const std::vector<std::uint8_t>& to, int by, Picture& out);

}  // namespace presentation
