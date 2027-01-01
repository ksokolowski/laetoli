// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include <doctest.h>

#include <cstdint>
#include <vector>

#include "presentation/colour_look.hpp"
#include "presentation/picture.hpp"

using presentation::ColourLook;

namespace {

// A look for the test's length, and the game's own again after it.
struct Looked {
    explicit Looked(const ColourLook& look) { presentation::set_colour_look(look); }
    ~Looked() { presentation::set_colour_look(ColourLook{}); }
    Looked(const Looked&) = delete;
    Looked& operator=(const Looked&) = delete;
};

constexpr std::uint8_t kA = 200, kB = 40;  // two greys, their mean 120

std::vector<std::uint8_t> picture(int width, int height, const std::vector<std::uint8_t>& greys) {
    std::vector<std::uint8_t> rgba;
    for (int i = 0; i < width * height; ++i) rgba.insert(rgba.end(), {greys[static_cast<std::size_t>(i)], greys[static_cast<std::size_t>(i)], greys[static_cast<std::size_t>(i)], 0xff});
    return rgba;
}

std::uint8_t grey_at(const std::vector<std::uint8_t>& rgba, int width, int x, int y) { return rgba[static_cast<std::size_t>((y * width + x) * 4)]; }

}  // namespace

TEST_CASE("colour look: the game's colours times 4 when it's off, spread to 255 for the full range") {
    CHECK(presentation::look_rgb(63, 0, 32) == std::array<std::uint8_t, 3>{252, 0, 128});
    const Looked full(ColourLook{0, true, false, false});
    CHECK(presentation::look_rgb(63, 0, 32) == std::array<std::uint8_t, 3>{255, 0, 130});
}

TEST_CASE("colour look: vivid leaves a grey grey and moves a colour away from it") {
    const Looked vivid(ColourLook{0, false, true, false});
    const std::array<std::uint8_t, 3> grey = presentation::look_rgb(40, 40, 40);
    CHECK(grey[0] == grey[1]);
    CHECK(grey[1] == grey[2]);
    const std::array<std::uint8_t, 3> blue = presentation::look_rgb(20, 20, 50);
    CHECK(blue[2] > 200);
    CHECK(blue[0] < 80);
}

TEST_CASE("colour look: a checkerboard's pixels become their two colours' mean, its edge only when loose") {
    constexpr int kSide = 7;
    std::vector<std::uint8_t> greys;
    for (int y = 0; y < kSide; ++y) {
        for (int x = 0; x < kSide; ++x) greys.push_back((x + y) % 2 == 0 ? kA : kB);
    }
    std::vector<std::uint8_t> strict = picture(kSide, kSide, greys);
    presentation::smooth_dither(strict, kSide, kSide, 1);
    CHECK(grey_at(strict, kSide, 3, 3) == 120);
    CHECK(grey_at(strict, kSide, 3, 0) == kB);  // on the edge, three neighbours: left
    std::vector<std::uint8_t> loose = picture(kSide, kSide, greys);
    presentation::smooth_dither(loose, kSide, kSide, 2);
    CHECK(grey_at(loose, kSide, 3, 0) == 120);
}

TEST_CASE("colour look: a single line between two of another colour isn't dither, and alternating rows are") {
    constexpr int kSide = 7;
    std::vector<std::uint8_t> line(kSide * kSide, kB);
    for (int x = 0; x < kSide; ++x) line[static_cast<std::size_t>(3 * kSide + x)] = kA;
    std::vector<std::uint8_t> one = picture(kSide, kSide, line);
    const std::vector<std::uint8_t> before = one;
    presentation::smooth_dither(one, kSide, kSide, 2);
    CHECK(one == before);
    std::vector<std::uint8_t> rows;
    for (int y = 0; y < kSide; ++y) {
        for (int x = 0; x < kSide; ++x) rows.push_back(y % 2 == 0 ? kA : kB);
    }
    std::vector<std::uint8_t> alternating = picture(kSide, kSide, rows);
    presentation::smooth_dither(alternating, kSide, kSide, 1);
    CHECK(grey_at(alternating, kSide, 3, 3) == 120);
}

TEST_CASE("colour look: the sky is its top quarter's commonest colour, darker at the top and lighter at the bottom, and nothing else") {
    constexpr int kWidth = 4, kHeight = 8;
    std::vector<std::uint8_t> greys(kWidth * kHeight, 100);
    greys[static_cast<std::size_t>(kWidth * kHeight - 1)] = 30;  // not the sky
    std::vector<std::uint8_t> sky = picture(kWidth, kHeight, greys);
    presentation::shade_sky(sky, kWidth, kHeight);
    CHECK(grey_at(sky, kWidth, 0, 0) == 88);
    CHECK(grey_at(sky, kWidth, 0, kHeight - 1) == 112);
    CHECK(grey_at(sky, kWidth, kWidth - 1, kHeight - 1) == 30);
}

TEST_CASE("colour look: all four on when the settings don't name them, Smoothed the dither's, and each off by its own word") {
    const presentation::ColourLook unset = presentation::picture_style({}).look;
    CHECK(unset == ColourLook{1, true, true, true});
    const presentation::ColourLook off =
        presentation::picture_style({{"dither_smoothing", "off"}, {"colour_range", "game"}, {"colours", "drawn"}, {"sky", "drawn"}}).look;
    CHECK(off == ColourLook{});
    CHECK(presentation::picture_style({{"dither_smoothing", "smoother"}}).look.dither == 2);
}
