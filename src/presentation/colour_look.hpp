// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace presentation {

// How Enhanced draws the game's colours, each a setting to try: each off is the game's own. Classic and every check
// have it all off.
struct ColourLook {
    int dither = 0;             // 0 as drawn; 1 checkerboards and alternate lines, each pixel the mean of its two colours; 2 their edges too
    bool full_range = false;    // 6 bits a channel spread to 0 to 255, not times 4, so white is 255 rather than 252
    bool vivid = false;         // more saturated, and a little more contrast
    bool sky_gradient = false;  // the backdrop's sky, its top quarter's commonest colour, darker at its top and lighter at its bottom

    bool operator==(const ColourLook& o) const { return dither == o.dither && full_range == o.full_range && vivid == o.vivid && sky_gradient == o.sky_gradient; }
};

// The look Enhanced's pictures are made in from now on: the style's when it's Enhanced, all off when it isn't.
void set_colour_look(const ColourLook& look);
const ColourLook& colour_look();

// A game colour, 6 bits a channel, in 8, as the look has it.
std::array<std::uint8_t, 3> look_rgb(std::uint8_t red, std::uint8_t green, std::uint8_t blue);

// The look's dither smoothing, on RGBA pixels at the game's size before they're upscaled; transparent pixels are left alone and
// match nothing.
void smooth_dither(std::vector<std::uint8_t>& rgba, int width, int height, int mode);

// The look's sky: the commonest opaque colour of the top quarter, shaded by row, darker at the top and lighter at the bottom.
void shade_sky(std::vector<std::uint8_t>& rgba, int width, int height);

}  // namespace presentation
