// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include <array>
#include <cstdint>
#include <vector>

#include "doctest.h"
#include "presentation/layered_draw.hpp"
#include "presentation/tally_text.hpp"

namespace {

// Sixteen greys, each colour lighter than the one before.
std::vector<std::uint8_t> greys() {
    std::vector<std::uint8_t> palette;
    for (int i = 0; i < 16; ++i) {
        for (int c = 0; c < 3; ++c) palette.push_back(static_cast<std::uint8_t>(i * 4));
    }
    return palette;
}

std::uint32_t argb_of(int colour, const std::vector<std::uint8_t>& palette) {
    const presentation::Rgba c = presentation::colour_of(static_cast<std::uint8_t>(colour), palette);
    return 0xff000000u | static_cast<std::uint32_t>(c[0]) << 16 | static_cast<std::uint32_t>(c[1]) << 8 | c[2];
}

}  // namespace

TEST_CASE("the summary's glyph colours: the darkest is the edge, the commonest of the rest the fill, with a light top and a darker shade") {
    const std::vector<std::uint8_t> palette = greys();
    std::array<int, 16> counts{};
    counts[1] = 30;   // the edge
    counts[9] = 40;   // the fill
    counts[5] = 12;   // the shade
    counts[14] = 6;   // the light
    counts[15] = 1;   // a corner's pixel, which is nothing
    const presentation::TextStyle style = presentation::tally_style(counts, palette);
    CHECK(style.outline == argb_of(1, palette));
    CHECK(style.middle == argb_of(9, palette));
    CHECK(style.bottom == argb_of(9, palette));
    CHECK(style.top == argb_of(14, palette));
    CHECK(style.shadow == argb_of(5, palette));
    CHECK(style.shadow_dx == 1);
}

TEST_CASE("the summary's glyph colours: a flat glyph has no shade and its top is its fill") {
    const std::vector<std::uint8_t> palette = greys();
    std::array<int, 16> counts{};
    counts[2] = 20;
    counts[11] = 50;
    const presentation::TextStyle style = presentation::tally_style(counts, palette);
    CHECK(style.top == argb_of(11, palette));
    CHECK(style.middle == argb_of(11, palette));
    CHECK_FALSE(style.has_shadow());
}

TEST_CASE("the summary's look: the bar's bold face, no shade and a whole pixel's edge, as the owner chose") {
    CHECK(presentation::kTallyLook.bold);
    CHECK_FALSE(presentation::kTallyLook.shade);
    CHECK_FALSE(presentation::kTallyLook.thin_edge);
}
