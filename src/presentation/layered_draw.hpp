// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <array>
#include <climits>
#include <cstdint>
#include <utility>
#include <vector>

#include "core/planar.hpp"
#include "presentation/canvas.hpp"
#include "presentation/picture.hpp"
#include "systems/scene_layers.hpp"

namespace presentation {

// What a layered picture is drawn with: a part over the canvas, the pixels ORed into a page, and black.

using Rgba = std::array<std::uint8_t, 4>;

// A page's pixel in its palette's colour, opaque.
Rgba colour_of(std::uint8_t pixel, const std::vector<std::uint8_t>& palette);

// Where on the canvas a picture may be drawn: rows [top, bottom), columns [left, right).
struct Clip {
    int top = 0;
    int bottom = INT_MAX;
    int left = 0;
    int right = INT_MAX;
};

// Over the canvas at (x, y), inside the clip: blended by its alpha, or, if it's opaque all through, copied.
void blit(Picture& canvas, const Picture& part, int x, int y, const Clip& clip, bool opaque);

// Bits ORed into the page: each pixel the colour it came out on the page, as a square `scale` wide, moved by `by`, inside the clip.
void paint_pixels(Picture& canvas, const systems::LayerPixels& p, const core::IndexedFrame& page, const std::vector<std::uint8_t>& palette, int scale, std::pair<int, int> by, const Clip& clip);

// A canvas of a picture's own geometry, its pixels in, for the HD face to draw over; and the picture those pixels are again.
Canvas canvas_of(const Picture& picture, int width, int height, int scale);
void picture_of(const Canvas& canvas, Picture& picture);
// The same for a window of it, `width` by `height` game pixels from (`left`, `top`), and that window's pixels put back.
Canvas canvas_window(const Picture& picture, int left, int top, int width, int height, int scale);
void put_window(const Canvas& window, Picture& picture);

// Black, opaque, in columns [left, right) of rows [top, bottom).
void black(Picture& canvas, int left, int top, int right, int bottom);

}  // namespace presentation
