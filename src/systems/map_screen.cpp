// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "systems/map_screen.hpp"

#include <algorithm>
#include <cstddef>

#include "core/places.hpp"
#include "core/video.hpp"
#include "core/word.hpp"
#include "systems/demo.hpp"
#include "systems/level.hpp"

namespace systems {
namespace {

constexpr std::size_t kImageWidth = 0x50;
constexpr int kImageHeight = 0xc8;
constexpr std::size_t kPlaneBytes = 0x3e80;
constexpr std::uint16_t kMarkerFrame = 457;      // the frame cs:9551 names by its width's place, ds:7522
constexpr std::uint16_t kMarkerPlaces = 0xb148;  // by level: x and y
constexpr std::uint16_t kWidths = 0x7190;
constexpr std::uint16_t kPalette = 0xb0e8;
constexpr int kPanEnd = 0x280;
constexpr int kVramStride = 0x28;

}  // namespace

void clear_video_memory(core::Video& video) { std::fill_n(video.vram.data(), static_cast<std::size_t>(core::Planar::kPlanes) * core::Planar::kPlaneBytes, std::uint8_t{0}); }

MapScreen::MapScreen(core::State& s, const core::ProgramData& data, const std::vector<std::uint8_t>& file, core::Video& video, int marker_place) : s_(s), video_(video), image_(file) {
    clear_video_memory(video);
    draw_marker(data, video, marker_place >= 0 ? marker_place : s.records.b(core::place::kLevelNumber));
    for (std::uint16_t i = 0; i < 48; ++i) palette_.push_back(data.byte(static_cast<std::uint16_t>(kPalette + i)));
}

// cs:9551: its mask, then its four planes, over the image.
void MapScreen::draw_marker(const core::ProgramData& data, const core::Video& video, int level) {
    const std::uint16_t x = data.word(static_cast<std::uint16_t>(kMarkerPlaces + level * 4));
    const std::uint16_t y = data.word(static_cast<std::uint16_t>(kMarkerPlaces + level * 4 + 2));
    const int width = data.byte(static_cast<std::uint16_t>(kWidths + kMarkerFrame * 2)) >> 3;
    const int height = data.byte(static_cast<std::uint16_t>(kWidths + kMarkerFrame * 2 + 1));
    const std::size_t plane_bytes = static_cast<std::size_t>(width) * height;
    const std::uint8_t* sprite = video.sprites.data() + video.sprite_at.at(kMarkerFrame);
    std::size_t at = static_cast<std::size_t>((y - 0x20) & 0xff) * kImageWidth + (x >> 3);
    for (int row = 0; row < height; ++row) {
        for (int col = 0; col < width; ++col) {
            const std::size_t here = static_cast<std::size_t>(row) * width + col;
            for (std::size_t plane = 0; plane < 4; ++plane) {
                std::uint8_t& byte = image_.at(at + col + plane * kPlaneBytes);
                byte = static_cast<std::uint8_t>((byte & ~sprite[here]) | sprite[here + (plane + 1) * plane_bytes]);
            }
        }
        at += kImageWidth;
    }
}

// cs:9662: what the pan's about to bring in, into the column just past it.
void MapScreen::copy_column(int column) {
    auto from = static_cast<std::size_t>(column);
    for (int plane = 0; plane < core::Planar::kPlanes; ++plane) {
        auto to = static_cast<std::uint16_t>(column);
        for (int row = 0; row < kImageHeight; ++row) {
            video_.vram.at(plane, to & 0x1fff) = image_.at(from);
            from += kImageWidth;
            to = static_cast<std::uint16_t>(to + kVramStride);
        }
    }
}

core::IndexedFrame MapScreen::page() const {
    core::IndexedFrame frame = frame_from(video_.vram, start(), core::IndexedFrame::kHeight, pan());
    for (int y = 0; y < core::IndexedFrame::kHeight; ++y) {
        auto* row = frame.pixels.data() + static_cast<std::size_t>(y) * core::IndexedFrame::kWidth;
        std::fill(row + kShownWidth, row + core::IndexedFrame::kWidth, std::uint8_t{0});
    }
    return frame;
}

std::vector<std::uint8_t> MapScreen::image_rows() const {
    std::vector<std::uint8_t> out(static_cast<std::size_t>(kImagePixels) * kImageHeight, 0);
    for (int y = 0; y + 1 < kImageHeight; ++y) {
        const std::size_t row = static_cast<std::size_t>(y + 1) * kImageWidth;
        for (int x = 0; x < kImagePixels; ++x) {
            const std::size_t byte = row + static_cast<std::size_t>(x >> 3);
            const int bit = 7 - (x & 7);
            int colour = 0;
            for (std::size_t plane = 0; plane < 4; ++plane) colour |= ((image_[byte + plane * kPlaneBytes] >> bit) & 1) << plane;
            out[static_cast<std::size_t>(y) * kImagePixels + x] = static_cast<std::uint8_t>(colour);
        }
    }
    return out;
}

bool MapScreen::step() {
    if (over_) return false;
    read_input(s_);
    if (x_ < kPanEnd) {
        const int was = x_++;
        if ((was & 7) == 0) copy_column((was >> 3) - 1);
    } else {
        --hold_;
    }
    over_ = s_.input_fire != 0 || hold_ == 0;
    return true;
}

}  // namespace systems
