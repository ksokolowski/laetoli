// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "presentation/pan_strip.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>

namespace presentation {

void PanStrip::set(const std::uint8_t* pixels, int width, int height, const std::vector<std::uint8_t>& palette, const PictureStyle& style) {
    strip_ = &cache_.styled(pixels, width, height, palette, style);
    scale_ = width > 0 ? strip_->width / width : 1;
    height_ = height;
    const std::uint8_t zero = 0;
    const Picture outside = picture_of(&zero, 1, 1, palette);
    std::memcpy(&outside_, outside.rgba.data(), sizeof(outside_));
}

const Picture& PanStrip::window(double left, double top, int width, int height) {
    if (strip_ == nullptr) return out_;
    const int out_width = width * scale_;
    const int out_height = height * scale_;
    out_.width = out_width;
    out_.height = out_height;
    out_.rgba.resize(static_cast<std::size_t>(out_width) * static_cast<std::size_t>(out_height) * 4);
    const auto from = static_cast<int>(std::lround(left * scale_));
    const auto down = static_cast<int>(std::lround(top * scale_));
    const int first = std::clamp(-from, 0, out_width);                // the window's first pixel on the strip
    const int last = std::clamp(strip_->width - from, first, out_width);  // and one past its last
    for (int y = 0; y < out_height; ++y) {
        std::uint8_t* row = out_.rgba.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(out_width) * 4;
        const int strip_y = y + down;
        const bool on_strip = strip_y >= 0 && strip_y < strip_->height;
        const int copy_from = on_strip ? first : out_width;
        for (int x = 0; x < copy_from; ++x) std::memcpy(row + static_cast<std::size_t>(x) * 4, &outside_, 4);
        if (!on_strip) continue;
        const std::uint8_t* strip_row = strip_->rgba.data() + static_cast<std::size_t>(strip_y) * static_cast<std::size_t>(strip_->width) * 4;
        if (last > first) std::memcpy(row + static_cast<std::size_t>(first) * 4, strip_row + static_cast<std::size_t>(from + first) * 4, static_cast<std::size_t>(last - first) * 4);
        for (int x = last; x < out_width; ++x) std::memcpy(row + static_cast<std::size_t>(x) * 4, &outside_, 4);
    }
    return out_;
}

void edged(const Picture& from, int width, Picture& out) {
    width = std::max(width, from.width);
    out.width = width;
    out.height = from.height;
    out.rgba.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(from.height) * 4);
    const int side = (width - from.width) / 2;
    for (int y = 0; y < from.height; ++y) {
        std::uint8_t* row = out.rgba.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(width) * 4;
        const std::uint8_t* own = from.rgba.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(from.width) * 4;
        for (int x = 0; x < side; ++x) std::memcpy(row + static_cast<std::size_t>(x) * 4, own, 4);
        std::memcpy(row + static_cast<std::size_t>(side) * 4, own, static_cast<std::size_t>(from.width) * 4);
        for (int x = side + from.width; x < width; ++x) std::memcpy(row + static_cast<std::size_t>(x) * 4, own + static_cast<std::size_t>(from.width - 1) * 4, 4);
    }
}

void centred(const Picture& from, int width, std::uint32_t fill, Picture& out) {
    width = std::max(width, from.width);
    out.width = width;
    out.height = from.height;
    out.rgba.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(from.height) * 4);
    const int side = (width - from.width) / 2;
    for (int y = 0; y < from.height; ++y) {
        std::uint8_t* row = out.rgba.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(width) * 4;
        for (int x = 0; x < width; ++x) std::memcpy(row + static_cast<std::size_t>(x) * 4, &fill, 4);
        std::memcpy(row + static_cast<std::size_t>(side) * 4, from.rgba.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(from.width) * 4, static_cast<std::size_t>(from.width) * 4);
    }
}

}  // namespace presentation
