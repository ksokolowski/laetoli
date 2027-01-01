// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

namespace presentation {

// What's drawn over a page, in the game's pixels. `scale` its own pixels for each, so HD text and bars keep their detail when the
// window's scale is above one; a Classic canvas is the page's own size, at one.
struct Canvas {
    int width = 0;
    int height = 0;
    int scale = 1;
    std::vector<std::uint32_t> pixels;
    // A window onto a picture `whole_width` by `whole_height` of our pixels, when that's not 0: `pixels` starts at its
    // (window_left, window_top). The HD face draws there in the picture's own places, and what it would draw outside the window
    // but inside the picture is lost and counted in `missed`.
    int window_left = 0;
    int window_top = 0;
    int whole_width = 0;
    int whole_height = 0;
    int missed = 0;

    Canvas() = default;
    Canvas(int w, int h, int s) : width(w), height(h), scale(s), pixels(static_cast<std::size_t>(w) * static_cast<std::size_t>(s) * static_cast<std::size_t>(h) * static_cast<std::size_t>(s)) {}

    int pixel_width() const { return width * scale; }
    int pixel_height() const { return height * scale; }
    bool empty() const { return pixels.empty(); }

    void fill(std::uint32_t colour) { pixels.assign(pixels.size(), colour); }

    // One pixel of our own, for a glyph already scaled.
    void pixel(int x, int y, std::uint32_t colour) {
        if (x < 0 || y < 0 || x >= pixel_width() || y >= pixel_height()) return;
        pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(pixel_width()) + static_cast<std::size_t>(x)] = colour;
    }

    // A rectangle in the game's pixels.
    void bar(int x, int y, int w, int h, std::uint32_t colour) {
        const int x0 = x * scale, y0 = y * scale, x1 = (x + w) * scale, y1 = (y + h) * scale;
        for (int py = y0; py < y1; ++py) {
            for (int px = x0; px < x1; ++px) pixel(px, py, colour);
        }
    }
};

// A canvas as the window takes it: its own pixels, and the game pixels they stand for.
struct Overlay {
    const std::uint32_t* pixels = nullptr;
    int width = 0;
    int height = 0;
    int scale = 1;

    bool empty() const { return pixels == nullptr || width <= 0 || height <= 0 || scale <= 0; }
};

inline Overlay overlay_of(const Canvas& canvas) {
    return Overlay{canvas.pixels.data(), canvas.width, canvas.height, canvas.scale};
}

}  // namespace presentation
