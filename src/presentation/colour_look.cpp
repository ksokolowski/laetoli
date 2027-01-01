// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "presentation/colour_look.hpp"

#include <algorithm>
#include <cstddef>
#include <unordered_map>

namespace presentation {
namespace {

constexpr int kDacScale = 4;  // 6 bits a colour to 8, as the game's own are shown
constexpr int kDacTop = 63;
constexpr int kByteTop = 255;

ColourLook& current() {
    static ColourLook look;
    return look;
}

std::uint8_t channel(std::uint8_t six) {
    const int v = std::min<int>(six, kDacTop);
    return static_cast<std::uint8_t>(current().full_range ? (v * kByteTop + kDacTop / 2) / kDacTop : v * kDacScale);
}

std::uint8_t clamped(int v) { return static_cast<std::uint8_t>(std::clamp(v, 0, kByteTop)); }

// Saturation from the colour's own light up by 13/10, then contrast round the middle up by 108/100.
std::array<std::uint8_t, 3> vivid(std::array<std::uint8_t, 3> c) {
    constexpr int kSaturation = 13, kSaturationOf = 10, kContrast = 108, kContrastOf = 100, kMiddle = 128;
    const int light = (299 * c[0] + 587 * c[1] + 114 * c[2]) / 1000;
    for (std::uint8_t& v : c) {
        const int saturated = light + (v - light) * kSaturation / kSaturationOf;
        v = clamped(kMiddle + (saturated - kMiddle) * kContrast / kContrastOf);
    }
    return c;
}

// The pixels as words, transparent as 0, with two of 0 all round so every neighbour two away can be read.
constexpr int kPad = 2;

std::vector<std::uint32_t> padded(const std::vector<std::uint8_t>& rgba, int width, int height) {
    const int w = width + 2 * kPad;
    std::vector<std::uint32_t> words(static_cast<std::size_t>(w) * static_cast<std::size_t>(height + 2 * kPad), 0);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            const std::uint8_t* p = &rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)) * 4];
            if (p[3] == 0) continue;
            words[static_cast<std::size_t>(y + kPad) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x + kPad)] =
                0xff000000u | p[0] | static_cast<std::uint32_t>(p[1]) << 8 | static_cast<std::uint32_t>(p[2]) << 16;
        }
    }
    return words;
}

// The colour a dithered pixel alternates with, or 0 if it isn't one. `at` reads a word by offset from the pixel.
template <typename At>
std::uint32_t dithered_with(std::uint32_t c, const At& at, int mode) {
    const std::uint32_t l = at(-1, 0), r = at(1, 0), u = at(0, -1), d = at(0, 1);
    if (l == c && r == c && u == c && d == c) return 0;  // most pixels: inside an area of their own colour
    const int corners = (at(-1, -1) == c) + (at(1, 1) == c) + (at(1, -1) == c) + (at(-1, 1) == c);
    // A checkerboard: the four beside it another colour, the four corners its own.
    if (l != 0 && l != c && l == r && l == u && l == d && corners == 4) return l;
    // Rows alternating, confirmed two rows on either way, so a line between two of another colour isn't taken; columns likewise.
    if (u != 0 && u != c && u == d && l == c && r == c && at(0, -2) == c && at(0, 2) == c) return u;
    if (l != 0 && l != c && l == r && u == c && d == c && at(-2, 0) == c && at(2, 0) == c) return l;
    if (mode < 2) return 0;
    // A checkerboard's edge: three of the four beside it one other colour, and two corners its own.
    for (const std::uint32_t o : {l, r, u, d}) {
        if (o == 0 || o == c) continue;
        if ((l == o) + (r == o) + (u == o) + (d == o) >= 3 && corners >= 2) return o;
    }
    return 0;
}

}  // namespace

void set_colour_look(const ColourLook& look) { current() = look; }

const ColourLook& colour_look() { return current(); }

std::array<std::uint8_t, 3> look_rgb(std::uint8_t red, std::uint8_t green, std::uint8_t blue) {
    const ColourLook& look = current();
    if (!look.full_range && !look.vivid) return {channel(red), channel(green), channel(blue)};
    // Callers ask a pixel at a time and the look divides, which the A12's build does in software: each colour once a thread.
    struct Slot {
        std::uint32_t key = ~0U;
        std::array<std::uint8_t, 3> rgb{};
    };
    constexpr int kSlotBits = 8;
    thread_local std::array<Slot, 1U << kSlotBits> slots{};
    const std::uint32_t key = red | static_cast<std::uint32_t>(green) << 8 | static_cast<std::uint32_t>(blue) << 16 |
                              static_cast<std::uint32_t>(look.full_range) << 24 | static_cast<std::uint32_t>(look.vivid) << 25;
    Slot& slot = slots[(key * 2654435761U) >> (32 - kSlotBits)];
    if (slot.key != key) {
        const std::array<std::uint8_t, 3> c{channel(red), channel(green), channel(blue)};
        slot = Slot{key, look.vivid ? vivid(c) : c};
    }
    return slot.rgb;
}

void smooth_dither(std::vector<std::uint8_t>& rgba, int width, int height, int mode) {
    if (mode <= 0 || width <= 0 || height <= 0) return;
    const std::vector<std::uint32_t> words = padded(rgba, width, height);
    const int w = width + 2 * kPad;
    for (int y = 0; y < height; ++y) {
        const std::size_t row = static_cast<std::size_t>(y + kPad) * static_cast<std::size_t>(w) + kPad;
        for (int x = 0; x < width; ++x) {
            const std::size_t i = row + static_cast<std::size_t>(x);
            const std::uint32_t c = words[i];
            if (c == 0) continue;
            const auto at = [&](int dx, int dy) { return words[i + static_cast<std::size_t>(static_cast<std::ptrdiff_t>(dy) * w + dx)]; };
            const std::uint32_t other = dithered_with(c, at, mode);
            if (other == 0) continue;
            std::uint8_t* q = &rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)) * 4];
            for (int k = 0; k < 3; ++k) q[k] = static_cast<std::uint8_t>((((c >> (8 * k)) & 0xffu) + ((other >> (8 * k)) & 0xffu) + 1) / 2);
        }
    }
}

void shade_sky(std::vector<std::uint8_t>& rgba, int width, int height) {
    constexpr int kTop = 88, kBottom = 112, kOf = 100;  // the colour times 88/100 at the top row, 112/100 at the bottom
    if (width <= 0 || height <= 1) return;
    std::unordered_map<std::uint32_t, int> counts;
    const auto word = [&](std::size_t i) { return static_cast<std::uint32_t>(rgba[i]) | static_cast<std::uint32_t>(rgba[i + 1]) << 8 | static_cast<std::uint32_t>(rgba[i + 2]) << 16; };
    const std::size_t top = static_cast<std::size_t>(width) * static_cast<std::size_t>(std::max(height / 4, 1)) * 4;  // a sky is at the top
    for (std::size_t i = 0; i + 3 < std::min(top, rgba.size()); i += 4) {
        if (rgba[i + 3] != 0) ++counts[word(i)];
    }
    if (counts.empty()) return;
    const std::uint32_t sky = std::max_element(counts.begin(), counts.end(), [](const auto& a, const auto& b) { return a.second < b.second; })->first;
    for (int y = 0; y < height; ++y) {
        const int times = kTop + (kBottom - kTop) * y / (height - 1);
        for (int x = 0; x < width; ++x) {
            const std::size_t i = (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)) * 4;
            if (rgba[i + 3] == 0 || word(i) != sky) continue;
            for (int k = 0; k < 3; ++k) rgba[i + static_cast<std::size_t>(k)] = clamped(rgba[i + static_cast<std::size_t>(k)] * times / kOf);
        }
    }
}

}  // namespace presentation
