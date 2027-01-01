// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "presentation/backdrop_tone.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>

#include "core/planar.hpp"
#include "presentation/layered_draw.hpp"

namespace presentation {
namespace {

constexpr int kWidth = core::IndexedFrame::kWidth;

// A pixel `d` past the backdrop's edge (0 the first one out), toned as `tone` says.
void tone_pixel(std::uint8_t* pixel, const systems::EdgeTone& tone, int d, const std::vector<std::uint8_t>& palette) {
    switch (tone.tone) {
        case systems::FillTone::None:
            return;
        case systems::FillTone::FadeTo: {
            const double t = tone.length <= 0 ? 1.0 : std::min(1.0, (d + 1) / static_cast<double>(tone.length));
            const Rgba to = colour_of(tone.colour, palette);
            for (std::size_t c = 0; c < 3; ++c) pixel[c] = static_cast<std::uint8_t>(std::lround(pixel[c] + (to[c] - pixel[c]) * t));
            return;
        }
        case systems::FillTone::Darken:
            for (std::size_t c = 0; c < 3; ++c) pixel[c] = static_cast<std::uint8_t>(std::lround(pixel[c] * (100 - tone.percent) / 100.0));
            return;
    }
}

}  // namespace

void tone_backdrop(std::vector<std::uint8_t>& rgba, int width, int height, int left, int top, const systems::FillRecipe& recipe, const std::vector<std::uint8_t>& palette) {
    const auto none = [](const systems::EdgeTone& t) { return t.tone == systems::FillTone::None; };
    if (none(recipe.tone_above) && none(recipe.tone_below) && none(recipe.tone_left) && none(recipe.tone_right)) return;
    for (int y = 0; y < height; ++y) {
        const int by = y - top;
        for (int x = 0; x < width; ++x) {
            const int bx = x - left;
            std::uint8_t* pixel = &rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)) * 4];
            if (by < 0) tone_pixel(pixel, recipe.tone_above, -1 - by, palette);
            if (by >= recipe.rows) tone_pixel(pixel, recipe.tone_below, by - recipe.rows, palette);
            if (bx < 0) tone_pixel(pixel, recipe.tone_left, -1 - bx, palette);
            if (bx >= kWidth) tone_pixel(pixel, recipe.tone_right, bx - kWidth, palette);
        }
    }
}

}  // namespace presentation
