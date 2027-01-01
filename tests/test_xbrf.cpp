// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
// xBRF against what docs/specs/xbrf.md says it does, on pictures made here.
#include <doctest.h>

#include <array>
#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>

#include "presentation/enhance/parallel_rows.hpp"
#include "presentation/enhance/xbrf.hpp"
#include "presentation/enhance/xbrf_hwdiv.hpp"

namespace {

using Pixel = std::array<std::uint8_t, 4>;

struct Image {
    int w;
    int h;
    std::vector<std::uint8_t> px;

    Image(int width, int height, const Pixel& fill) : w(width), h(height), px(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4) {
        for (std::size_t i = 0; i < px.size(); i += 4)
            for (std::size_t c = 0; c < 4; ++c) px[i + c] = fill[c];
    }
    void set(int x, int y, const Pixel& p) {
        const std::size_t o = offset(x, y);
        for (std::size_t c = 0; c < 4; ++c) px[o + c] = p[c];
    }
    std::size_t offset(int x, int y) const {
        return (static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)) * 4;
    }
};

Pixel pixel_of(const std::vector<std::uint8_t>& out, int out_w, int x, int y) {
    const std::size_t o = (static_cast<std::size_t>(y) * static_cast<std::size_t>(out_w) + static_cast<std::size_t>(x)) * 4;
    return {out[o], out[o + 1], out[o + 2], out[o + 3]};
}

std::vector<std::uint8_t> nearest(const Image& img, int s) {
    Image big(img.w * s, img.h * s, {0, 0, 0, 0});
    for (int y = 0; y < big.h; ++y)
        for (int x = 0; x < big.w; ++x) {
            const std::size_t o = img.offset(x / s, y / s);
            big.set(x, y, {img.px[o], img.px[o + 1], img.px[o + 2], img.px[o + 3]});
        }
    return big.px;
}

// The spec's blend, written out again: f into b by m/n.
Pixel spec_blend(const Pixel& b, const Pixel& f, unsigned m, unsigned n) {
    const unsigned wf = f[3] * m;
    const unsigned wb = b[3] * (n - m);
    const unsigned t = wf + wb;
    if (t == 0) return {0, 0, 0, 0};
    Pixel out{};
    for (std::size_t c = 0; c < 3; ++c) out[c] = static_cast<std::uint8_t>((f[c] * wf + b[c] * wb + t / 2) / t);
    out[3] = static_cast<std::uint8_t>((t + n / 2) / n);
    return out;
}

// A few colours in blobs and lines, some half clear: enough for every pattern to fire.
Image busy_picture(int w, int h, bool opaque) {
    const std::array<Pixel, 5> pal = {{{0, 0, 0, 255}, {250, 240, 230, 255}, {200, 30, 30, 255}, {20, 60, 210, 255}, {90, 200, 90, 128}}};
    Image img(w, h, pal[0]);
    std::uint32_t seed = 12345;
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            seed = seed * 1103515245u + 12345u;
            std::size_t idx = ((x / 3 + y / 5) % 3 == 0) ? 1 : 0;
            if (x == y || x + y == w / 2) idx = 2;
            if ((seed >> 16) % 11 == 0) idx = (seed >> 20) % 5;
            if (opaque && idx == 4) idx = 3;
            img.set(x, y, pal[idx]);
        }
    return img;
}

}  // namespace

TEST_CASE("xbrf: size, scale 1, and a flat picture stays flat") {
    const Pixel colour = {12, 34, 56, 200};
    const Image img(7, 5, colour);
    CHECK(enhance::xbrf_scale(img.px, 7, 5, 1) == img.px);
    for (int s = 2; s <= 6; ++s) {
        const auto out = enhance::xbrf_scale(img.px, 7, 5, s);
        const auto su = static_cast<std::size_t>(s);
        REQUIRE(out.size() == 7 * su * 5 * su * 4);
        CHECK(out == nearest(img, s));
    }
    CHECK_THROWS_AS(enhance::xbrf_scale(img.px, 7, 5, 7), std::invalid_argument);
    CHECK_THROWS_AS(enhance::xbrf_scale(img.px, 7, 5, 0), std::invalid_argument);
    CHECK_THROWS_AS(enhance::xbrf_scale(img.px, 7, 4, 2), std::invalid_argument);
}

TEST_CASE("xbrf: a lone pixel rounds its four corners toward the field, and the field is untouched") {
    const Pixel field = {0, 0, 0, 255};
    const Pixel dot = {201, 101, 3, 255};
    Image img(7, 7, field);
    img.set(3, 3, dot);

    // s = 2: every cell is the corner pattern's 21/100, worked by hand:
    // wf = 255*21 = 5355, wb = 255*79 = 20145, so red (201*20145 + 12750) / 25500 = 159.
    const auto out2 = enhance::xbrf_scale(img.px, 7, 7, 2);
    for (int y = 6; y < 8; ++y)
        for (int x = 6; x < 8; ++x) CHECK(pixel_of(out2, 14, x, y) == Pixel{159, 80, 2, 255});

    const std::array<unsigned, 5> corner_weight = {21, 45, 68, 86, 97};
    for (int s = 2; s <= 6; ++s) {
        CAPTURE(s);
        const auto out = enhance::xbrf_scale(img.px, 7, 7, s);
        const int ow = 7 * s;
        const Pixel rounded = spec_blend(dot, field, corner_weight[static_cast<std::size_t>(s - 2)], 100);
        for (int y = 0; y < ow; ++y)
            for (int x = 0; x < ow; ++x) {
                const bool in_dot = x / s == 3 && y / s == 3;
                if (!in_dot) CHECK(pixel_of(out, ow, x, y) == field);
            }
        const int a = 3 * s;
        const int b = 3 * s + s - 1;
        CHECK(pixel_of(out, ow, a, a) == rounded);
        CHECK(pixel_of(out, ow, b, a) == rounded);
        CHECK(pixel_of(out, ow, a, b) == rounded);
        CHECK(pixel_of(out, ow, b, b) == rounded);
        if (s >= 3) CHECK(pixel_of(out, ow, 3 * s + s / 2, 3 * s + s / 2) == dot);
    }
}

TEST_CASE("xbrf: a diagonal line is softened and a horizontal one isn't") {
    const Pixel ground = {30, 30, 30, 255};
    const Pixel ink = {240, 220, 40, 255};
    Image flat(12, 12, ground);
    Image diag(12, 12, ground);
    for (int i = 0; i < 12; ++i) {
        flat.set(i, 5, ink);
        diag.set(i, i, ink);
    }
    for (int s = 2; s <= 6; ++s) {
        CAPTURE(s);
        CHECK(enhance::xbrf_scale(flat.px, 12, 12, s) == nearest(flat, s));
        const auto out = enhance::xbrf_scale(diag.px, 12, 12, s);
        int mixed = 0;
        for (int y = 0; y < 12 * s; ++y)
            for (int x = 0; x < 12 * s; ++x) {
                const Pixel p = pixel_of(out, 12 * s, x, y);
                if (p != ground && p != ink) ++mixed;
            }
        CHECK(mixed > 0);
    }
}

TEST_CASE("xbrf: alpha counts in the blend") {
    const Pixel clear = {0, 0, 0, 0};
    const Pixel solid = {40, 80, 120, 255};

    SUBCASE("an opaque dot on a clear field keeps its colour and loses alpha at its corners") {
        Image img(5, 5, clear);
        img.set(2, 2, solid);
        const auto out = enhance::xbrf_scale(img.px, 5, 5, 2);
        // wf = 0, wb = 255*79: colour stays, alpha (20145 + 50) / 100 = 201.
        for (int y = 4; y < 6; ++y)
            for (int x = 4; x < 6; ++x) CHECK(pixel_of(out, 10, x, y) == Pixel{40, 80, 120, 201});
    }
    SUBCASE("a clear dot in an opaque field takes the field's colour at alpha 54") {
        Image img(5, 5, solid);
        img.set(2, 2, clear);
        const auto out = enhance::xbrf_scale(img.px, 5, 5, 2);
        // wf = 255*21 = 5355, wb = 0: alpha (5355 + 50) / 100 = 54.
        for (int y = 4; y < 6; ++y)
            for (int x = 4; x < 6; ++x) CHECK(pixel_of(out, 10, x, y) == Pixel{40, 80, 120, 54});
    }
    SUBCASE("clear into clear is all zeros") {
        // A clear pixel with colour, one opaque pixel diagonal to it: its bottom-right corner is a
        // diagonal line, and clear black blended into it has no weight at all.
        const Pixel tinted = {10, 20, 30, 0};
        Image img(6, 6, clear);
        img.set(2, 2, tinted);
        img.set(3, 3, {255, 255, 255, 255});
        const auto out = enhance::xbrf_scale(img.px, 6, 6, 2);
        CHECK(pixel_of(out, 12, 4, 4) == tinted);
        CHECK(pixel_of(out, 12, 5, 4) == tinted);
        CHECK(pixel_of(out, 12, 4, 5) == tinted);
        CHECK(pixel_of(out, 12, 5, 5) == clear);
    }
}

TEST_CASE("xbrf: an opaque picture stays opaque to its edges") {
    const Image img = busy_picture(23, 17, true);
    for (int s = 2; s <= 6; ++s) {
        CAPTURE(s);
        const auto out = enhance::xbrf_scale(img.px, 23, 17, s);
        bool opaque = true;
        for (std::size_t i = 3; i < out.size(); i += 4) opaque = opaque && out[i] == 255;
        CHECK(opaque);
    }
}

// FNV-1a over the bytes.
std::uint64_t hash_of(const std::vector<std::uint8_t>& rgba) {
    std::uint64_t h = 1469598103934665603ull;
    for (const std::uint8_t b : rgba) {
        h ^= b;
        h *= 1099511628211ull;
    }
    return h;
}

// Pinned from the first, plain implementation: a faster one must decide the same.
TEST_CASE("xbrf: a busy picture's bytes are the first implementation's") {
    const std::array<std::uint64_t, 5> pins = {0xb8c1769fd9883b71ull, 0x45b8cc84ce7261c9ull, 0x675a6e90b6c980c4ull,
                                               0x96a0bb355266fd1aull, 0x6fc4f0b725ed5f50ull};
    const Image img = busy_picture(40, 30, false);
    for (int s = 2; s <= 6; ++s) {
        CAPTURE(s);
        CHECK(hash_of(enhance::xbrf_scale(img.px, 40, 30, s)) == pins[static_cast<std::size_t>(s - 2)]);
    }
}

TEST_CASE("xbrf: threaded and serial give the same bytes") {
    const Image img = busy_picture(96, 80, false);
    for (int s = 2; s <= 6; ++s) {
        CAPTURE(s);
        enhance::set_parallel_rows_enabled(false);
        const auto serial = enhance::xbrf_scale(img.px, 96, 80, s);
        enhance::set_parallel_rows_enabled(true);
        const auto threaded = enhance::xbrf_scale(img.px, 96, 80, s);
        CHECK(serial == threaded);
        CHECK(serial != nearest(img, s));
    }
}

TEST_CASE("xbrf: the default tuning is the specification's, and another one decides otherwise") {
    const Image img = busy_picture(40, 30, false);
    const enhance::XbrfTuning spec;
    CHECK(hash_of(enhance::xbrf_scale(img.px, 40, 30, 3, spec)) == 0x45b8cc84ce7261c9ull);
    enhance::XbrfTuning loose = spec;
    loose.alike_below = 200.0;
    loose.strong_ratio = 1.5;
    const auto other = enhance::xbrf_scale(img.px, 40, 30, 3, loose);
    CHECK(other.size() == static_cast<std::size_t>(120 * 90 * 4));
    CHECK(hash_of(other) != 0x45b8cc84ce7261c9ull);
}

TEST_CASE("xbrf: the copy for CPUs with hardware divide gives the first's bytes, at every factor") {
    // Few colours, so its corners round and blend, and some see-through, so the blend weighs by alpha.
    constexpr std::array<Pixel, 5> kColours{{{0, 0, 0, 255}, {200, 40, 40, 255}, {40, 200, 90, 255}, {250, 250, 250, 128}, {30, 30, 220, 0}}};
    std::uint32_t seed = 7;
    for (int w : {1, 5, 23}) {
        for (int h : {1, 4, 17}) {
            Image picture(w, h, kColours[0]);
            for (int y = 0; y < h; ++y) {
                for (int x = 0; x < w; ++x) {
                    seed = seed * 1664525U + 1013904223U;
                    picture.set(x, y, kColours[(seed >> 16) % kColours.size()]);
                }
            }
            for (int scale = 2; scale <= 6; ++scale) REQUIRE(enhance_hwdiv::xbrf_scale(picture.px, w, h, scale) == enhance::xbrf_scale(picture.px, w, h, scale));
        }
    }
}
