// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include <doctest.h>

#include "presentation/colour_walk.hpp"

using presentation::Picture;
using presentation::walk_colours;
using presentation::walked;

TEST_CASE("a byte walks a step at a time and stops where it's going") {
    CHECK(walked(40, 10, 0) == 40);
    CHECK(walked(40, 10, 12) == 28);
    CHECK(walked(40, 10, 30) == 10);
    CHECK(walked(40, 10, 200) == 10);
    CHECK(walked(10, 40, 12) == 22);
    CHECK(walked(10, 40, 31) == 40);
    CHECK(walked(7, 7, 5) == 7);
}

TEST_CASE("a picture between two is each byte as far as the walk has gone") {
    constexpr int kWide = 3;
    constexpr int kTall = 40;  // enough rows for the pool to split them
    Picture from{kWide, kTall, {}};
    Picture to{kWide, kTall, {}};
    for (int i = 0; i < kWide * kTall * 4; ++i) {
        from.rgba.push_back(static_cast<std::uint8_t>(i * 7));
        to.rgba.push_back(static_cast<std::uint8_t>(i * 13 + 5));
    }
    Picture out;
    walk_colours(from, to, 0, out);
    CHECK(out.rgba == from.rgba);
    walk_colours(from, to, 255, out);
    CHECK(out.rgba == to.rgba);
    walk_colours(from, to, 20, out);
    REQUIRE(out.rgba.size() == from.rgba.size());
    CHECK(out.width == kWide);
    CHECK(out.height == kTall);
    bool each = true;
    for (std::size_t i = 0; i < out.rgba.size(); ++i) each = each && out.rgba[i] == walked(from.rgba[i], to.rgba[i], 20);
    CHECK(each);
}

TEST_CASE("with no picture to walk to, a pixel goes where its palette colours go") {
    using presentation::walk_by_palette;
    // Two colours, 6 bits each: red going to dark blue, white going to grey.
    const std::vector<std::uint8_t> from{60, 0, 0, 60, 60, 60};
    const std::vector<std::uint8_t> to{0, 0, 20, 30, 30, 30};
    // A red pixel, a white one, and one half way between them, as a scaler blends neighbours.
    const Picture picture{3, 1, {240, 0, 0, 255, 240, 240, 240, 255, 240, 120, 120, 200}};
    Picture out;
    walk_by_palette(picture, from, to, 0, out);
    CHECK(out.rgba == picture.rgba);
    walk_by_palette(picture, from, to, 1000, out);
    // Each colour's end, the blend's half way between the ends, and alpha kept.
    CHECK(out.rgba == std::vector<std::uint8_t>{0, 0, 80, 255, 120, 120, 120, 255, 60, 60, 100, 200});
    walk_by_palette(picture, from, to, 40, out);
    CHECK(out.rgba == std::vector<std::uint8_t>{200, 0, 40, 255, 200, 200, 200, 255, 200, 80, 100, 200});
}
