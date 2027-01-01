// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "presentation/close_in.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>

namespace presentation {

void close_in(const Picture& from, int scale, Circle circle, std::uint32_t outside, Picture& out) {
    out.width = from.width;
    out.height = from.height;
    out.rgba.resize(from.rgba.size());
    const double cx = circle.x * scale;
    const double cy = circle.y * scale;
    const double r = std::max(0.0, circle.radius * scale);
    for (int y = 0; y < from.height; ++y) {
        const std::size_t row = static_cast<std::size_t>(y) * static_cast<std::size_t>(from.width) * 4;
        const double dy = y + 0.5 - cy;
        const double reach = r * r - dy * dy;  // inside, the row runs from cx - √reach to cx + √reach
        int first = from.width;
        int last = from.width;
        if (reach > 0.0) {
            const double half = std::sqrt(reach);
            first = std::clamp(static_cast<int>(std::ceil(cx - half - 0.5)), 0, from.width);
            last = std::clamp(static_cast<int>(std::floor(cx + half - 0.5)) + 1, first, from.width);
        }
        for (int x = 0; x < first; ++x) std::memcpy(out.rgba.data() + row + static_cast<std::size_t>(x) * 4, &outside, 4);
        std::memcpy(out.rgba.data() + row + static_cast<std::size_t>(first) * 4, from.rgba.data() + row + static_cast<std::size_t>(first) * 4, static_cast<std::size_t>(last - first) * 4);
        for (int x = last; x < from.width; ++x) std::memcpy(out.rgba.data() + row + static_cast<std::size_t>(x) * 4, &outside, 4);
    }
}

}  // namespace presentation
