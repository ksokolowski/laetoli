// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "presentation/layered_draw.hpp"

#include "presentation/colour_look.hpp"

#include <algorithm>

#include "presentation/layered_chunks.hpp"

namespace presentation {
namespace {

constexpr std::size_t kLevelColours = 16;

std::size_t index(int x, int y, int width) { return static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x); }

}  // namespace

Rgba colour_of(std::uint8_t pixel, const std::vector<std::uint8_t>& palette) {
    const std::uint8_t mask = palette.size() / 3 > kLevelColours ? 0xff : 0xf;
    const std::size_t at = static_cast<std::size_t>(pixel & mask) * 3;
    if (at + 2 >= palette.size()) return Rgba{0, 0, 0, 0xff};
    const std::array<std::uint8_t, 3> rgb = look_rgb(palette[at], palette[at + 1], palette[at + 2]);
    return Rgba{rgb[0], rgb[1], rgb[2], 0xff};
}

void blit(Picture& canvas, const Picture& part, int x, int y, const Clip& clip, bool opaque) {
    const int first = std::max(std::max(0, clip.left) - x, 0);
    const int last = std::min(part.width, std::min(canvas.width, clip.right) - x);
    if (first >= last) return;
    const auto width = static_cast<std::size_t>(last - first) * 4;
    for (int row = std::max(0, clip.top - y); row < std::min(part.height, clip.bottom - y); ++row) {
        const std::uint8_t* src = &part.rgba[index(first, row, part.width) * 4];
        std::uint8_t* dst = &canvas.rgba[index(x + first, y + row, canvas.width) * 4];
        if (opaque) {
            std::copy(src, src + width, dst);
            continue;
        }
        for (std::size_t i = 0; i < width; i += 4) {
            const unsigned a = src[i + 3];
            if (a == 0) continue;
            if (a == 0xff) {
                std::copy(src + i, src + i + 3, dst + i);
                continue;
            }
            for (std::size_t c = i; c < i + 3; ++c) dst[c] = blended(src[c], dst[c], a);
        }
    }
}

void paint_pixels(Picture& canvas, const systems::LayerPixels& p, const core::IndexedFrame& page, const std::vector<std::uint8_t>& palette, int s, std::pair<int, int> by, const Clip& clip) {
    for (int bit = 0; bit < 8; ++bit) {
        if ((p.bits >> (7 - bit) & 1) == 0) continue;
        const Rgba c = colour_of(page.pixels[index(p.x + bit, p.y, core::IndexedFrame::kWidth)], palette);
        const int left = (p.x + bit) * s + by.first;
        const int above = p.y * s + by.second;
        for (int y = std::max({above, clip.top, 0}); y < std::min(above + s, clip.bottom); ++y) {
            for (int x = std::max({left, clip.left, 0}); x < std::min({left + s, clip.right, canvas.width}); ++x) std::copy(c.begin(), c.end(), canvas.rgba.begin() + static_cast<std::ptrdiff_t>(index(x, y, canvas.width) * 4));
        }
    }
}

void black(Picture& canvas, int left, int top, int right, int bottom) {
    const std::array<std::uint8_t, 4> opaque{0, 0, 0, 0xff};
    for (int y = top; y < bottom; ++y) {
        for (int x = left; x < right; ++x) std::copy(opaque.begin(), opaque.end(), canvas.rgba.begin() + static_cast<std::ptrdiff_t>(index(x, y, canvas.width) * 4));
    }
}

// A canvas of a picture's own geometry, its pixels in, for the HD face to draw over.
Canvas canvas_of(const Picture& picture, int width, int height, int scale) {
    Canvas canvas{width, height, scale};
    std::size_t from = 0;
    for (std::size_t to = 0; to < canvas.pixels.size() && from + 4 <= picture.rgba.size(); ++to, from += 4) {
        canvas.pixels[to] = static_cast<std::uint32_t>(0xff000000u | picture.rgba[from] << 16 | picture.rgba[from + 1] << 8 | picture.rgba[from + 2]);
    }
    return canvas;
}

// The picture those pixels are again.
void picture_of(const Canvas& canvas, Picture& picture) {
    picture.rgba.resize(canvas.pixels.size() * 4);
    std::size_t to = 0;
    for (const std::uint32_t pixel : canvas.pixels) {
        picture.rgba[to++] = static_cast<std::uint8_t>((pixel >> 16) & 0xffu);
        picture.rgba[to++] = static_cast<std::uint8_t>((pixel >> 8) & 0xffu);
        picture.rgba[to++] = static_cast<std::uint8_t>(pixel & 0xffu);
        picture.rgba[to++] = 0xff;
    }
}

Canvas canvas_window(const Picture& picture, int left, int top, int width, int height, int scale) {
    Canvas window{width, height, scale};
    window.window_left = left * scale;
    window.window_top = top * scale;
    window.whole_width = picture.width;
    window.whole_height = picture.height;
    for (int y = 0; y < window.pixel_height(); ++y) {
        for (int x = 0; x < window.pixel_width(); ++x) {
            const std::size_t from = index(window.window_left + x, window.window_top + y, picture.width) * 4;
            window.pixels[index(x, y, window.pixel_width())] = 0xff000000u | static_cast<std::uint32_t>(picture.rgba[from]) << 16 | static_cast<std::uint32_t>(picture.rgba[from + 1]) << 8 | picture.rgba[from + 2];
        }
    }
    return window;
}

void put_window(const Canvas& window, Picture& picture) {
    for (int y = 0; y < window.pixel_height(); ++y) {
        for (int x = 0; x < window.pixel_width(); ++x) {
            const std::uint32_t pixel = window.pixels[index(x, y, window.pixel_width())];
            const std::size_t to = index(window.window_left + x, window.window_top + y, picture.width) * 4;
            picture.rgba[to] = static_cast<std::uint8_t>((pixel >> 16) & 0xffu);
            picture.rgba[to + 1] = static_cast<std::uint8_t>((pixel >> 8) & 0xffu);
            picture.rgba[to + 2] = static_cast<std::uint8_t>(pixel & 0xffu);
            picture.rgba[to + 3] = 0xff;
        }
    }
}

}  // namespace presentation
