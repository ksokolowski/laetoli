// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
// Reading a page from the planes a byte at a time gives what reading it a pixel at a time gave, wherever it starts and however it's panned.
#include <cstdint>
#include <memory>

#include "core/planar.hpp"
#include "doctest.h"
#include "systems/level.hpp"

namespace {

constexpr int kRowBytes = 0x28;

// The reader as it was before 2026-11-08: a pixel at a time, a bit from each plane.
core::IndexedFrame by_pixel(const core::Planar& vram, std::uint16_t start, int rows, int pan) {
    core::IndexedFrame frame;
    for (int y = 0; y < rows; ++y) {
        for (int x = 0; x < core::IndexedFrame::kWidth; ++x) {
            const auto at = static_cast<std::uint16_t>(start + y * kRowBytes + (x + pan) / 8);
            const int bit = 7 - (x + pan) % 8;
            int colour = 0;
            for (int plane = 0; plane < core::Planar::kPlanes; ++plane) colour |= ((vram.at(plane, at) >> bit) & 1) << plane;
            frame.pixels[static_cast<std::size_t>(y) * core::IndexedFrame::kWidth + static_cast<std::size_t>(x)] = static_cast<std::uint8_t>(colour);
        }
    }
    return frame;
}

std::unique_ptr<core::Planar> noise() {
    auto vram = std::make_unique<core::Planar>();
    std::uint32_t seed = 0x2d8a;
    for (int plane = 0; plane < core::Planar::kPlanes; ++plane) {
        for (std::size_t i = 0; i < core::Planar::kPlaneBytes; ++i) {
            seed = seed * 1664525u + 1013904223u;
            vram->at(plane, static_cast<std::uint16_t>(i)) = static_cast<std::uint8_t>(seed >> 24);
        }
    }
    return vram;
}

}  // namespace

TEST_CASE("a page read a byte at a time is the page read a pixel at a time") {
    const auto vram = noise();
    for (const std::uint16_t start : {std::uint16_t{0}, std::uint16_t{0x1234}, std::uint16_t{0xfff0}, std::uint16_t{0xffff}}) {
        for (int pan = 0; pan < 8; ++pan) {
            for (const int rows : {1, 13, core::IndexedFrame::kHeight}) {
                CAPTURE(start);
                CAPTURE(pan);
                CAPTURE(rows);
                CHECK(systems::frame_from(*vram, start, rows, pan).pixels == by_pixel(*vram, start, rows, pan).pixels);
            }
        }
    }
}

TEST_CASE("a page's first pixel is each plane's top bit") {
    auto vram = std::make_unique<core::Planar>();
    vram->at(0, 0) = 0x80;
    vram->at(2, 0) = 0x80;
    vram->at(3, 0) = 0x01;
    const core::IndexedFrame frame = systems::frame_from(*vram, 0, 1);
    CHECK(frame.pixels[0] == 0b0101);
    CHECK(frame.pixels[7] == 0b1000);
    CHECK(frame.pixels[1] == 0);
}
