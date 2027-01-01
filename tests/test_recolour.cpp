// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include <doctest.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <vector>

#include "presentation/enhance/upscale.hpp"
#include "presentation/picture.hpp"
#include "presentation/recolour.hpp"
#include "presentation/side_fill.hpp"

namespace {

constexpr int kWidth = 48, kHeight = 32;

// Four colours in stripes, steps and a diagonal, for the scaler to blend; entry 2 only from row 8 down.
std::vector<std::uint8_t> page() {
    constexpr std::uint8_t kStripes[3] = {0, 1, 3};
    std::vector<std::uint8_t> pixels;
    for (int y = 0; y < kHeight; ++y) {
        for (int x = 0; x < kWidth; ++x) pixels.push_back(y < 8 ? kStripes[(x / 3) % 3] : static_cast<std::uint8_t>(x > y ? 1 : (x + y) % 5 == 0 ? 2 : 3));
    }
    return pixels;
}

// 256 entries, as the title's pages have: the four used ones, the rest black.
std::vector<std::uint8_t> colours(int light) {
    std::vector<std::uint8_t> palette(256 * 3, 0);
    const int rgb[4][3] = {{10, 20, 30}, {60, 50, 10}, {30, 60, 20}, {50, 10, 40}};
    for (std::size_t e = 0; e < 4; ++e) {
        for (std::size_t c = 0; c < 3; ++c) palette[e * 3 + c] = static_cast<std::uint8_t>(rgb[e][c] * light / 100);
    }
    return palette;
}

presentation::PictureStyle xbrf() {
    presentation::PictureStyle style;
    style.enhanced = true;
    style.profile = "xbrf";
    style.scale = 2;
    return style;
}

presentation::Picture upscaled(const std::vector<std::uint8_t>& pixels, const std::vector<std::uint8_t>& palette) {
    return presentation::styled(presentation::picture_of(pixels.data(), kWidth, kHeight, palette), xbrf());
}

}  // namespace

TEST_CASE("recolouring: a page upscaled once, drawn in a fade's darker colours, is the page upscaled in them, near enough") {
    const std::vector<std::uint8_t> pixels = page();
    const presentation::Picture whole = upscaled(pixels, colours(100));
    presentation::Recolouring recolouring;
    recolouring.make(whole, pixels.data(), kWidth, kHeight, colours(100));
    presentation::Picture drawn;
    recolouring.draw(colours(100), drawn);
    REQUIRE(drawn.width == whole.width);
    for (const int light : {100, 60, 25}) {
        recolouring.draw(colours(light), drawn);
        const presentation::Picture real = upscaled(pixels, colours(light));
        long off = 0;
        long far = 0;
        for (std::size_t i = 0; i < real.rgba.size(); ++i) {
            const int d = std::abs(real.rgba[i] - drawn.rgba[i]);
            off += d;
            far += d > 8 ? 1 : 0;
        }
        CHECK(static_cast<double>(off) / static_cast<double>(real.rgba.size()) < 1.0);
        CHECK(static_cast<double>(far) / static_cast<double>(real.rgba.size()) < 0.01);
    }
}

TEST_CASE("recolouring: two entries of one colour may be a fade's pass apart, not more") {
    std::vector<std::uint8_t> pixels = page();
    pixels[0] = 4;  // entry 4, the colour of entry 0
    std::vector<std::uint8_t> palette = colours(100);
    std::copy_n(palette.begin(), 3, palette.begin() + 12);
    presentation::Recolouring recolouring;
    recolouring.make(upscaled(pixels, palette), pixels.data(), kWidth, kHeight, palette);
    CHECK(recolouring.keeps_apart(palette));
    palette[12] = static_cast<std::uint8_t>(palette[0] + 4);
    CHECK(recolouring.keeps_apart(palette));
    palette[12] = static_cast<std::uint8_t>(palette[0] + 6);
    CHECK_FALSE(recolouring.keeps_apart(palette));
    palette[200 * 3] = 63;  // an entry no pixel uses
    palette[12] = palette[0];
    CHECK(recolouring.keeps_apart(palette));
}

TEST_CASE("a fade's steps upscale the page once, and a step that parts two of its colours once more") {
    std::vector<std::uint8_t> pixels = page();
    pixels[0] = 4;
    // Entry 4 the colour of entry 0 all through the fade.
    const auto step = [](int light) {
        std::vector<std::uint8_t> palette = colours(light);
        std::copy_n(palette.begin(), 3, palette.begin() + 12);
        return palette;
    };
    const std::vector<std::uint8_t> whole = step(100);
    presentation::StyledCache cache;
    const unsigned long before = enhance::upscale_stats().calls;
    for (const int light : {10, 30, 50, 70, 90}) cache.styled(pixels.data(), kWidth, kHeight, step(light), xbrf(), &whole);
    CHECK(enhance::upscale_stats().calls == before + 1);
    std::vector<std::uint8_t> parted = whole;
    parted[12] = 0;
    const presentation::Picture& shown = cache.styled(pixels.data(), kWidth, kHeight, parted, xbrf(), &whole);
    CHECK(enhance::upscale_stats().calls == before + 2);
    CHECK(shown.rgba == upscaled(pixels, parted).rgba);  // made in those colours, so the same
    // With no fade, the page is upscaled in its colours as before.
    CHECK(cache.styled(pixels.data(), kWidth, kHeight, colours(40), xbrf()).rgba == upscaled(pixels, colours(40)).rgba);
}

TEST_CASE("recolouring again into the same picture writes only what changed, the same as drawing it whole, and says which rows") {
    // Entry 2 only below row 8 of the page; entry 1 above too.
    const std::vector<std::uint8_t> pixels = page();
    const std::vector<std::uint8_t> whole = colours(100);
    presentation::Recolouring recolouring;
    recolouring.make(upscaled(pixels, whole), pixels.data(), kWidth, kHeight, whole);
    presentation::Picture shown;
    presentation::PictureRows rows;
    recolouring.draw(colours(60), shown, &rows);
    CHECK(rows.top == 0);
    CHECK(rows.bottom == shown.height);
    std::vector<std::uint8_t> step = colours(60);
    step[2 * 3] = 5;  // entry 2 alone moves
    rows = {};
    recolouring.draw(step, shown, &rows);
    presentation::Picture fresh;
    presentation::Recolouring again;
    again.make(upscaled(pixels, whole), pixels.data(), kWidth, kHeight, whole);
    again.draw(step, fresh);
    CHECK(shown.rgba == fresh.rgba);
    CHECK(rows.top >= 7 * 2);  // where entry 2 is, as the scaler blends it a pixel up
    CHECK(rows.bottom <= shown.height);
    rows = {};
    recolouring.draw(step, shown, &rows);
    CHECK(rows.empty());
    recolouring.forget_drawn();
    recolouring.draw(step, shown, &rows);
    CHECK(rows.bottom - rows.top == shown.height);
}

TEST_CASE("a still page's changed rows: a fade's step the rows it moved, a page made again all of them, and none once taken") {
    const std::vector<std::uint8_t> pixels = page();
    const std::vector<std::uint8_t> whole = colours(100);
    presentation::StyledCache cache;
    const int height = cache.styled(pixels.data(), kWidth, kHeight, colours(50), xbrf(), &whole).height;
    presentation::PictureRows rows = cache.take_changed();
    CHECK(rows.bottom - rows.top == height);
    CHECK(cache.take_changed().empty());
    std::vector<std::uint8_t> step = colours(50);
    step[2 * 3] = 5;
    cache.styled(pixels.data(), kWidth, kHeight, step, xbrf(), &whole);
    rows = cache.take_changed();
    CHECK(!rows.empty());
    CHECK(rows.top > 0);
    cache.styled(pixels.data(), kWidth, kHeight, colours(30), xbrf());  // no fade: upscaled
    rows = cache.take_changed();
    CHECK(rows.bottom - rows.top == height);
}

TEST_CASE("a fade's step with sides round the page: only the middle's changed rows and the sides change, and they make it whole") {
    const std::vector<std::uint8_t> pixels = page();
    const std::vector<std::uint8_t> whole = colours(100);
    presentation::StyledCache cache;
    presentation::SideFill sides;
    presentation::Picture texture;  // what a display holds, made only from the parts said to change
    const auto show = [&](const std::vector<std::uint8_t>& palette) {
        const presentation::Picture& page_shown = cache.styled(pixels.data(), kWidth, kHeight, palette, xbrf(), &whole);
        const presentation::Picture& out = sides.fill({pixels.data(), kWidth, kHeight, &palette, &cache}, page_shown, (kWidth + 16) * 2, kHeight * 2);
        const presentation::PictureChange change = sides.take_changed();
        if (texture.width != out.width) texture = presentation::Picture{out.width, out.height, std::vector<std::uint8_t>(out.rgba.size(), 0)};
        for (const presentation::PictureRect& r : presentation::changed_rects(change, out.width, out.height)) {
            for (int y = r.y; y < r.y + r.height; ++y) {
                const auto from = (static_cast<std::size_t>(y) * static_cast<std::size_t>(out.width) + static_cast<std::size_t>(r.x)) * 4;
                std::copy_n(out.rgba.begin() + static_cast<std::ptrdiff_t>(from), static_cast<std::size_t>(r.width) * 4, texture.rgba.begin() + static_cast<std::ptrdiff_t>(from));
            }
        }
        CHECK(texture.rgba == out.rgba);
        return change;
    };
    CHECK(show(colours(50)).rows.bottom == kHeight * 2);  // the first: whole
    std::vector<std::uint8_t> step = colours(50);
    step[2 * 3] = 5;  // entry 2 alone moves, below the top stripes
    const presentation::PictureChange change = show(step);
    CHECK(change.rows.top > 0);
    CHECK(change.across == 16);
    for (const int light : {55, 60, 65}) show(colours(light));
}

TEST_CASE("recolouring: a mix's share is the clamped quotient it was, without dividing outside the pair") {
    // The share as it was worked out, a divide on every pair.
    const auto divided = [](long along, long length) {
        return length == 0 ? 0 : static_cast<int>(std::clamp(along * 256 / length, 0L, 255L));
    };
    // A pixel and two colours are channels 0 .. 255, so both dot products are within 3 * 255 * 255 either way, and `length` >= 0.
    constexpr long kMost = 3L * 255 * 255;
    for (long length = 0; length <= 1200; ++length) {
        for (long along = -length - 3; along <= length + 3; ++along) REQUIRE(presentation::mix_share(along, length) == divided(along, length));
    }
    std::uint32_t seed = 1;
    const auto next = [&seed](long most) {
        seed = seed * 1664525U + 1013904223U;
        return static_cast<long>(seed >> 8) % (most + 1);
    };
    for (int i = 0; i < 200000; ++i) {
        const long length = next(kMost);
        const long along = next(2 * kMost) - kMost;
        REQUIRE(presentation::mix_share(along, length) == divided(along, length));
        REQUIRE(presentation::mix_share(length - 1, length) == divided(length - 1, length));
    }
    // Where a rounding would show: each `along` at which the share reaches a whole number, and the one before, long pairs too.
    for (long length = 1201; length <= kMost; length += 97) {
        for (long share = 1; share < 256; ++share) {
            const long first = (share * length + 255) / 256;
            REQUIRE(presentation::mix_share(first, length) == divided(first, length));
            REQUIRE(presentation::mix_share(first - 1, length) == divided(first - 1, length));
        }
    }
    for (const long length : {1L, 2L, 255L, 256L, 257L, kMost - 1, kMost}) {
        for (const long along : {-kMost, -1L, 0L, 1L, length - 1, length, length + 1, kMost}) REQUIRE(presentation::mix_share(along, length) == divided(along, length));
    }
}
