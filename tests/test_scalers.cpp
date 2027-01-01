// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
// Each scaler's output on a picture made here, of no game, against Olduvai's own pins: the same hashes mean the same scalers, byte for byte.
#include <doctest.h>

#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "presentation/enhance/parallel_rows.hpp"
#include "presentation/enhance/upscale.hpp"
#include "presentation/picture.hpp"

namespace {

// Flat ground, hard stripes, a checker, diagonals, noise, fractional alpha and lone dots: what the scalers branch on. Olduvai's, so its pins hold.
std::vector<std::uint8_t> test_picture() {
    constexpr int w = 64, h = 48;
    const std::uint8_t pal[4][4] = {{0, 0, 0, 255}, {255, 255, 255, 255}, {255, 0, 0, 255}, {0, 0, 255, 255}};
    std::vector<std::uint8_t> px(static_cast<std::size_t>(w) * h * 4, 0);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            int idx = 0;
            if (y < 8) {
                idx = 0;
            } else if (y < 16) {
                idx = (x / 4) % 4;
            } else if (y < 24) {
                idx = (x / 2 + y / 2) & 3;
            } else if (y < 32) {
                idx = (x + y) & 3;
            } else if (x == 0 || x == 63) {
                idx = 3;
            } else {
                std::uint32_t s = static_cast<std::uint32_t>(x + 1) * 2654435761u ^ static_cast<std::uint32_t>(y + 31) * 40503u ^ 0x9e3779b9u;
                s ^= s >> 13;
                s *= 0x5bd1e995u;
                s ^= s >> 15;
                idx = static_cast<int>(s & 3u);
            }
            const std::size_t o = (static_cast<std::size_t>(y) * w + static_cast<std::size_t>(x)) * 4;
            for (std::size_t c = 0; c < 4; ++c) px[o + c] = pal[idx][c];
        }
    }
    for (int y = 40; y < 44; ++y) {
        for (int x = 0; x < w; ++x) {
            const std::size_t o = (static_cast<std::size_t>(y) * w + static_cast<std::size_t>(x)) * 4;
            px[o] = 96;
            px[o + 1] = 160;
            px[o + 2] = 224;
            px[o + 3] = static_cast<std::uint8_t>(x * 3 + y * 11 + 16);
        }
    }
    for (const auto& dot : {std::pair<int, int>{32, 12}, {33, 25}, {4, 45}}) {
        const std::size_t o = (static_cast<std::size_t>(dot.second) * w + static_cast<std::size_t>(dot.first)) * 4;
        px[o] = 200;
        px[o + 1] = 120;
        px[o + 2] = 20;
        px[o + 3] = 200;
    }
    for (int x = 0; x < w; x += 16) {
        const std::size_t o = (static_cast<std::size_t>(36) * w + static_cast<std::size_t>(x) + 7) * 4;
        px[o] = px[o + 1] = px[o + 2] = px[o + 3] = 0;
    }
    return px;
}

// Olduvai's Hash64: its offset is one digit short of FNV-1a's, and its pins are made with it.
std::uint64_t hash_of(const std::vector<std::uint8_t>& rgba) {
    std::uint64_t h = 1469598103934665603ull;
    for (const std::uint8_t b : rgba) {
        h ^= b;
        h *= 1099511628211ull;
    }
    return h;
}

}  // namespace

TEST_CASE("scalers: each profile at each scale is Olduvai's, byte for byte") {
    static const std::map<std::string, std::uint64_t> kPins = {
        {"native:2", 0x9e10db102671c0f3ull},
        {"native:3", 0xa75d99c9a220264aull},
        {"native:4", 0x23a8d1cbfbe43cc3ull},
        {"native:5", 0x67270a0f00e04342ull},
        {"native:6", 0x376f7ac86cc41973ull},
        {"native:7", 0xfcdbc1028a146f9aull},
        {"retro:2", 0x9e10db102671c0f3ull},
        {"retro:3", 0xa75d99c9a220264aull},
        {"retro:4", 0x23a8d1cbfbe43cc3ull},
        {"retro:5", 0x67270a0f00e04342ull},
        {"retro:6", 0x376f7ac86cc41973ull},
        {"retro:7", 0xfcdbc1028a146f9aull},
        {"smooth:2", 0xdda0fd3c3c1680a8ull},
        {"smooth:3", 0xc8fd78cc8b2c672full},
        {"smooth:4", 0x687604bd309d86acull},
        {"smooth:5", 0x67270a0f00e04342ull},
        {"smooth:6", 0x376f7ac86cc41973ull},
        {"smooth:7", 0xfcdbc1028a146f9aull},
        {"eagle:2", 0x374d2ac61b61fd21ull},
        {"eagle:3", 0xc8fd78cc8b2c672full},
        {"eagle:4", 0xdc880b9065f95b4full},
        {"eagle:5", 0x67270a0f00e04342ull},
        {"eagle:6", 0x376f7ac86cc41973ull},
        {"eagle:7", 0xfcdbc1028a146f9aull},
        {"mmpx:2", 0x101f5befa0c421baull},
        {"mmpx:3", 0xc8fd78cc8b2c672full},
        {"mmpx:4", 0x6bcf631f031bee98ull},
        {"mmpx:5", 0x67270a0f00e04342ull},
        {"mmpx:6", 0x376f7ac86cc41973ull},
        {"mmpx:7", 0xfcdbc1028a146f9aull},
        {"xbrf:2", 0x673c832f94b51cbaull},  // Olduvai's pin for xBRZ: xBRF gives the same bytes
        {"xbrf:3", 0x8405125d0a86f3d5ull},  // Olduvai's pin for xBRZ: xBRF gives the same bytes
        {"xbrf:4", 0x94a869f335c0212full},  // Olduvai's pin for xBRZ: xBRF gives the same bytes
        {"xbrf:5", 0x93cdfc192fa18e2full},  // Olduvai's pin for xBRZ: xBRF gives the same bytes
        {"xbrf:6", 0x16dd7706c90d7860ull},  // Olduvai's pin for xBRZ: xBRF gives the same bytes
        {"xbrf:7", 0xfcdbc1028a146f9aull},  // Olduvai's pin for xBRZ: xBRF gives the same bytes
        {"omniscale:2", 0xc3125eb48cdafd0full},
        {"omniscale:3", 0x464d610e77bb4728ull},
        {"omniscale:4", 0xce33f2477c131cecull},
        {"omniscale:5", 0x4e5fb3b93782b5b7ull},
        {"omniscale:6", 0x979e09d6c5ff982cull},
        {"omniscale:7", 0xfcdbc1028a146f9aull}
    };
    const auto src = test_picture();
    for (const std::string& profile : enhance::supported_hd_profiles()) {
        for (int scale = 2; scale <= 7; ++scale) {
            const std::string cell = profile + ":" + std::to_string(scale);
            const auto pin = kPins.find(cell);
            REQUIRE_MESSAGE(pin != kPins.end(), cell);
            CHECK_MESSAGE(hash_of(enhance::upscale_rgba(src, 64, 48, scale, profile)) == pin->second, cell);
        }
    }
}

TEST_CASE("scalers: an unknown profile isn't one, and scale 1 is the picture") {
    CHECK_FALSE(enhance::is_supported_hd_profile("xbr"));
    const auto src = test_picture();
    CHECK(enhance::upscale_rgba(src, 64, 48, 1, "mmpx") == src);
}

TEST_CASE("the styled picture is kept for a page that hasn't changed, and made again for one that has") {
    presentation::StyledCache cache;
    std::vector<std::uint8_t> page(64 * 48, 3);
    page[100] = 9;
    std::vector<std::uint8_t> palette(48);
    for (std::size_t i = 0; i < palette.size(); ++i) palette[i] = static_cast<std::uint8_t>(i);
    presentation::PictureStyle style;
    style.enhanced = true;
    style.profile = "xbrf";
    style.scale = 2;
    const presentation::Picture* first = &cache.styled(page.data(), 64, 48, palette, style);
    const std::vector<std::uint8_t> kept = first->rgba;
    CHECK(&cache.styled(page.data(), 64, 48, palette, style) == first);
    CHECK(cache.styled(page.data(), 64, 48, palette, style).rgba == kept);
    page[200] = 9;
    CHECK(cache.styled(page.data(), 64, 48, palette, style).rgba != kept);
    page[200] = 3;
    CHECK(cache.styled(page.data(), 64, 48, palette, style).rgba == kept);
    style.scale = 3;
    CHECK(cache.styled(page.data(), 64, 48, palette, style).width == 64 * 3);
    palette[9 * 3] = 63;
    style.scale = 2;
    CHECK(cache.styled(page.data(), 64, 48, palette, style).rgba != kept);
    // A palette entry no pixel uses, written: the same colours, so not upscaled again.
    const unsigned long calls = enhance::upscale_stats().calls;
    palette[5 * 3] = 40;
    const std::vector<std::uint8_t> now = cache.styled(page.data(), 64, 48, palette, style).rgba;
    CHECK(enhance::upscale_stats().calls == calls);
    palette[5 * 3] = 15;
    CHECK(cache.styled(page.data(), 64, 48, palette, style).rgba == now);
    CHECK(enhance::upscale_stats().calls == calls);
}

TEST_CASE("things done in parallel are each done once, and rows inside them run without the pool") {
    constexpr int kThings = 7;
    constexpr int kRows = 100;
    std::vector<int> done(kThings, 0);
    std::vector<int> rows(kThings, 0);
    enhance::parallel_items(kThings, [&](int from, int to) {
        for (int i = from; i < to; ++i) {
            ++done[static_cast<std::size_t>(i)];
            // Enough rows to be split, were this not inside: it must come back, and as one band.
            int bands = 0;
            enhance::parallel_rows(kRows, [&](int y0, int y1) {
                ++bands;
                rows[static_cast<std::size_t>(i)] += y1 - y0;
            });
            CHECK(bands == 1);
        }
    });
    for (int i = 0; i < kThings; ++i) {
        CHECK(done[static_cast<std::size_t>(i)] == 1);
        CHECK(rows[static_cast<std::size_t>(i)] == kRows);
    }
    int alone = 0;
    enhance::parallel_items(1, [&](int from, int to) { alone += to - from; });
    CHECK(alone == 1);
}
