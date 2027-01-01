// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstdint>
#include <vector>

#include "presentation/picture.hpp"

namespace presentation {

// A picture wider than the screen, upscaled once, and a window onto it at any offset: a pan shown at the display's rate costs a
// copy a picture rather than an upscale.
class PanStrip {
public:
    // The strip, `width` by `height` colour indices, in its colours and the style's upscale. Kept while nothing's changed.
    void set(const std::uint8_t* pixels, int width, int height, const std::vector<std::uint8_t>& palette, const PictureStyle& style);
    // `width` game pixels of the strip from game pixel `left`, which may be between pixels or past either end: colour 0 there.
    const Picture& window(double left, int width) { return window(left, 0.0, width, height_); }
    // And `height` rows from row `top`, the same way.
    const Picture& window(double left, double top, int width, int height);

private:
    StyledCache cache_;
    const Picture* strip_ = nullptr;
    int scale_ = 1;
    int height_ = 0;
    std::uint32_t outside_ = 0;
    Picture out_;
};

// `from` in the middle of a picture `width` pixels wide, its sides its own first and last columns drawn on, as a level's bar is.
void edged(const Picture& from, int width, Picture& out);
// `from` in the middle of a picture `width` pixels wide, its sides `fill`.
void centred(const Picture& from, int width, std::uint32_t fill, Picture& out);

}  // namespace presentation
