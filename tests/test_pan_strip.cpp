// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "doctest.h"
#include "presentation/close_in.hpp"
#include "presentation/pan_strip.hpp"
#include "presentation/side_fill.hpp"

namespace {

// A strip 8 by 2 of colours 1 to 8 a row, red standing for each colour's index, and colour 0 green.
std::vector<std::uint8_t> strip_pixels() {
    std::vector<std::uint8_t> pixels;
    for (int y = 0; y < 2; ++y) {
        for (int x = 0; x < 8; ++x) pixels.push_back(static_cast<std::uint8_t>(x + 1));
    }
    return pixels;
}

std::vector<std::uint8_t> palette() {
    std::vector<std::uint8_t> colours(16 * 3, 0);
    colours[1] = 63;  // colour 0: green
    for (int c = 1; c < 9; ++c) colours[static_cast<std::size_t>(c) * 3] = static_cast<std::uint8_t>(c * 7);
    return colours;
}

std::vector<int> reds(const presentation::Picture& p, int row) {
    std::vector<int> out;
    for (int x = 0; x < p.width; ++x) out.push_back(p.rgba[(static_cast<std::size_t>(row) * p.width + x) * 4]);
    return out;
}

int red(int colour) { return colour * 7 * 4; }  // 6 bits to 8, as the DAC

}  // namespace

TEST_CASE("a pan strip's window is the strip from its left, colour 0 past its ends, and goes between pixels at a scale") {
    const std::vector<std::uint8_t> pixels = strip_pixels();
    presentation::PanStrip strip;
    presentation::PictureStyle classic;
    strip.set(pixels.data(), 8, 2, palette(), classic);

    const presentation::Picture& inside = strip.window(2, 4);
    CHECK(inside.width == 4);
    CHECK(inside.height == 2);
    CHECK(reds(inside, 1) == std::vector<int>{red(3), red(4), red(5), red(6)});

    const presentation::Picture& past = strip.window(-2, 12);
    const std::vector<int> row = reds(past, 0);
    CHECK(row.front() == 0);
    CHECK(row[2] == red(1));
    CHECK(row[9] == red(8));
    CHECK(row[10] == 0);
    CHECK(past.rgba[1] == 63 * 4);  // green: colour 0, not black

    presentation::PictureStyle doubled;
    doubled.enhanced = true;
    doubled.profile = "retro";
    doubled.scale = 2;
    strip.set(pixels.data(), 8, 2, palette(), doubled);
    const presentation::Picture& half = strip.window(1.5, 2);
    CHECK(half.width == 4);
    CHECK(reds(half, 0) == std::vector<int>{red(2), red(3), red(3), red(4)});
}

TEST_CASE("the close-in keeps what's inside its circle, by each pixel's centre, at the picture's scale, and fills the rest") {
    presentation::Picture from{8, 8, std::vector<std::uint8_t>(8 * 8 * 4, 200)};
    presentation::Picture out;
    const std::uint32_t outside = 0xff000000;
    presentation::close_in(from, 2, {2.0, 2.0, 1.0}, outside, out);  // at scale 2: the centre 4, 4 and radius 2, in its pixels
    const auto at = [&](int x, int y) { return out.rgba[(static_cast<std::size_t>(y) * 8 + x) * 4]; };
    CHECK(out.width == 8);
    CHECK(at(4, 4) == 200);
    CHECK(at(3, 3) == 200);
    CHECK(at(5, 4) == 200);
    CHECK(at(6, 4) == 0);   // its centre 6.5 is 2.5 from 4
    CHECK(at(2, 2) == 0);   // 1.5 and 1.5 across: 2.12 away
    CHECK(at(0, 0) == 0);
    presentation::close_in(from, 2, {2.0, 2.0, 0.0}, outside, out);
    CHECK(at(4, 4) == 0);
}

TEST_CASE("a picture centred in a wider one has its sides filled") {
    presentation::Picture from{2, 1, {9, 9, 9, 255, 8, 8, 8, 255}};
    presentation::Picture out;
    presentation::centred(from, 6, 0x01020304, out);
    REQUIRE(out.width == 6);
    CHECK(out.rgba[0] == 4);
    CHECK(out.rgba[2 * 4] == 9);
    CHECK(out.rgba[3 * 4] == 8);
    CHECK(out.rgba[5 * 4] == 4);
}

TEST_CASE("a still picture's sides carry an edge of one colour on, and are blurred from the picture otherwise") {
    // 8 by 4 game pixels, shown at 2: the left edge all colour 1, the right edge colours 5 and 8 down it.
    std::vector<std::uint8_t> pixels(32, 3);
    for (int y = 0; y < 4; ++y) {
        pixels[static_cast<std::size_t>(y) * 8] = 1;
        pixels[static_cast<std::size_t>(y) * 8 + 7] = y < 2 ? 5 : 8;
    }
    const presentation::Picture game = presentation::picture_of(pixels.data(), 8, 4, palette());
    presentation::Picture shown{16, 8, {}};  // the picture at 2, nearest
    for (int y = 0; y < 8; ++y) {
        for (int x = 0; x < 16; ++x) {
            const presentation::Picture one = presentation::picture_of(&pixels[static_cast<std::size_t>(y / 2) * 8 + static_cast<std::size_t>(x / 2)], 1, 1, palette());
            shown.rgba.insert(shown.rgba.end(), one.rgba.begin(), one.rgba.end());
        }
    }
    const std::vector<std::uint8_t> colours = palette();
    const presentation::StillPicture still{pixels.data(), 8, 4, &colours, nullptr};
    presentation::SideFill sides;
    const presentation::Picture& out = sides.fill(still, shown, 24, 8);
    REQUIRE(out.width == 24);
    REQUIRE(out.height == 8);
    for (int y = 0; y < 8; ++y) {
        const std::vector<int> row = reds(out, y);
        for (int x = 0; x < 4; ++x) CHECK(row[static_cast<std::size_t>(x)] == red(1));
        for (int x = 0; x < 16; ++x) CHECK(row[static_cast<std::size_t>(x + 4)] == shown.rgba[(static_cast<std::size_t>(y) * 16 + static_cast<std::size_t>(x)) * 4]);
        for (int x = 20; x < 24; ++x) {
            CHECK(row[static_cast<std::size_t>(x)] > 0);  // from the picture, not black
            CHECK(row[static_cast<std::size_t>(x)] < red(8));  // darkened
        }
    }
    const std::vector<std::uint8_t> kept = out.rgba;
    CHECK(&sides.fill(still, shown, 24, 8) == &out);
    CHECK(out.rgba == kept);

    // Taller: the picture whole in the middle rows, and above and below from the picture, its top and bottom rows not one colour.
    const presentation::Picture& tall = sides.fill(still, shown, 16, 12);
    REQUIRE(tall.height == 12);
    CHECK(std::equal(shown.rgba.begin(), shown.rgba.end(), tall.rgba.begin() + 2 * 16 * 4));
    for (const int y : {0, 1, 10, 11}) {
        for (const int r : reds(tall, y)) {
            CHECK(r > 0);
            CHECK(r < red(8));
        }
    }
}

TEST_CASE("a still picture whose left and right edges are one colour is on that colour all round") {
    std::vector<std::uint8_t> pixels(32, 3);
    for (int y = 0; y < 4; ++y) pixels[static_cast<std::size_t>(y) * 8] = pixels[static_cast<std::size_t>(y) * 8 + 7] = 1;
    const presentation::Picture game = presentation::picture_of(pixels.data(), 8, 4, palette());
    const std::vector<std::uint8_t> colours = palette();
    presentation::SideFill sides;
    const presentation::Picture& out = sides.fill({pixels.data(), 8, 4, &colours, nullptr}, game, 12, 8);
    for (const int y : {0, 1, 6, 7}) {
        for (const int r : reds(out, y)) CHECK(r == red(1));
    }
    CHECK(reds(out, 3)[0] == red(1));
    CHECK(reds(out, 3)[5] == red(3));
}

TEST_CASE("a still picture as big as the result is itself, with nothing round it to fill") {
    std::vector<std::uint8_t> pixels(8 * 4);
    for (std::size_t i = 0; i < pixels.size(); ++i) pixels[i] = static_cast<std::uint8_t>(1 + i % 7);  // no edge one colour
    const std::vector<std::uint8_t> colours = palette();
    const presentation::Picture game = presentation::picture_of(pixels.data(), 8, 4, colours);
    presentation::SideFill sides;
    const presentation::Picture& out = sides.fill({pixels.data(), 8, 4, &colours, nullptr}, game, 8, 4);
    CHECK(out.width == 8);
    CHECK(out.height == 4);
    CHECK(out.rgba == game.rgba);
}

TEST_CASE("the blurred cover is a pixel each four game pixels, one colour stays that colour darkened, and a spot spreads and fades") {
    presentation::Picture flat{10, 6, {}};
    for (int i = 0; i < 60; ++i) flat.rgba.insert(flat.rgba.end(), {200, 100, 50, 0xff});
    const presentation::Picture cover = presentation::blurred_cover(flat, 30, 13);
    REQUIRE(cover.width == 8);  // 30 game pixels, four a cover pixel, rounded up
    REQUIRE(cover.height == 4);
    for (std::size_t i = 0; i < cover.rgba.size(); i += 4) {
        CHECK(cover.rgba[i] == 120);
        CHECK(cover.rgba[i + 1] == 60);
        CHECK(cover.rgba[i + 2] == 30);
        CHECK(cover.rgba[i + 3] == 0xff);
    }
    presentation::Picture spot{40, 40, std::vector<std::uint8_t>(40 * 40 * 4, 0)};
    for (int y = 16; y < 24; ++y) {
        for (int x = 16; x < 24; ++x) spot.rgba[static_cast<std::size_t>((y * 40 + x) * 4)] = 255;
    }
    const presentation::Picture blurred = presentation::blurred_cover(spot, 40, 40);
    const auto red_at = [&](int x, int y) { return blurred.rgba[static_cast<std::size_t>((y * blurred.width + x) * 4)]; };
    CHECK(red_at(4, 4) > red_at(2, 4));
    CHECK(red_at(2, 4) > red_at(0, 4));
    CHECK(red_at(4, 4) < 153);  // spread out: less than the spot's own red darkened
    CHECK(red_at(1, 4) > 0);  // over about ten game pixels
}

TEST_CASE("a still picture's middle is copied in again only where its cache changed it, or whole if it isn't a cache's") {
    std::vector<std::uint8_t> pixels(32, 3);
    for (int y = 0; y < 4; ++y) pixels[static_cast<std::size_t>(y) * 8] = 1;
    std::vector<std::uint8_t> colours = palette();
    presentation::StyledCache cache;  // Classic: the page as it is
    const presentation::Picture& shown = cache.styled(pixels.data(), 8, 4, colours, presentation::PictureStyle{});
    presentation::SideFill sides;
    CHECK(reds(sides.fill({pixels.data(), 8, 4, &colours, &cache}, shown, 12, 4), 0)[2] == red(1));
    presentation::PictureChange changed = sides.take_changed();
    CHECK(changed.rows.top == 0);
    CHECK(changed.rows.bottom == 4);
    sides.fill({pixels.data(), 8, 4, &colours, &cache}, shown, 12, 4);  // the same: nothing changed
    changed = sides.take_changed();
    CHECK(changed.rows.empty());
    CHECK(changed.across == 0);
    colours[1 * 3] = 40;  // colour 1, at the left edge: the middle's rows and the sides
    cache.styled(pixels.data(), 8, 4, colours, presentation::PictureStyle{});
    CHECK(reds(sides.fill({pixels.data(), 8, 4, &colours, &cache}, shown, 12, 4), 0)[2] == shown.rgba[0]);
    CHECK(shown.rgba[0] != red(1));
    changed = sides.take_changed();
    CHECK(changed.rows.bottom - changed.rows.top == 4);
    CHECK(changed.across == 2);
    presentation::Picture drawn = shown;
    drawn.rgba[0] = 100;  // not a cache's: copied whole every time
    CHECK(reds(sides.fill({pixels.data(), 8, 4, &colours, &cache}, drawn, 12, 4), 0)[2] == 100);
    drawn.rgba[0] = 90;
    CHECK(reds(sides.fill({pixels.data(), 8, 4, &colours, nullptr}, drawn, 12, 4), 0)[2] == 90);
}

TEST_CASE("the parts of a picture a change covers: its rows across, and the frame round its middle") {
    const std::vector<presentation::PictureRect> rects = presentation::changed_rects({{3, 5}, 2, 1}, 10, 8);
    REQUIRE(rects.size() == 5);
    CHECK(rects[0].y == 3);
    CHECK(rects[0].height == 2);
    CHECK(rects[0].width == 10);
    CHECK(rects[1].height == 1);  // above
    CHECK(rects[2].y == 7);  // below
    CHECK(rects[3].width == 2);  // left, between them
    CHECK(rects[3].height == 6);
    CHECK(rects[4].x == 8);
    CHECK(presentation::changed_rects({}, 10, 8).empty());
    CHECK(presentation::changed_rects({{0, 20}, 0, 0}, 10, 8)[0].height == 8);
}

TEST_CASE("the blurred cover made only in some columns is the whole cover's there, to the byte") {
    presentation::Picture busy{40, 25, {}};
    std::uint32_t seed = 7;
    for (int i = 0; i < 40 * 25; ++i) {
        seed = seed * 1103515245U + 12345U;
        busy.rgba.insert(busy.rgba.end(), {static_cast<std::uint8_t>(seed >> 24), static_cast<std::uint8_t>(seed >> 16), static_cast<std::uint8_t>(seed >> 8), 0xff});
    }
    const presentation::Picture whole = presentation::blurred_cover(busy, 90, 50);
    REQUIRE(whole.width == 23);
    const std::vector<presentation::ColumnSpan> parts{{0, 3}, {11, 12}, {19, 23}};
    const presentation::Picture part = presentation::blurred_cover(busy, 90, 50, parts);
    REQUIRE(part.width == whole.width);
    REQUIRE(part.height == whole.height);
    for (int y = 0; y < whole.height; ++y) {
        for (const presentation::ColumnSpan& span : parts) {
            for (int x = span.first; x < span.end; ++x) {
                const auto i = static_cast<std::size_t>((y * whole.width + x) * 4);
                CHECK(std::equal(part.rgba.begin() + static_cast<std::ptrdiff_t>(i), part.rgba.begin() + static_cast<std::ptrdiff_t>(i + 4), whole.rgba.begin() + static_cast<std::ptrdiff_t>(i)));
            }
        }
    }
    CHECK(part.rgba[static_cast<std::size_t>(5 * 4)] == 0);  // outside them, black
}
