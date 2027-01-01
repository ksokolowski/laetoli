// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "systems/colour_fades.hpp"

#include <cstddef>

namespace systems {
namespace {

std::uint8_t lower_by_4(std::uint8_t v) { return static_cast<std::uint8_t>(v > 4 ? v - 4 : 0); }

}  // namespace

void fade_in_colours(std::vector<std::uint8_t>& dac, int colours, const std::uint8_t* target, const std::function<void()>& retrace) {
    for (;;) {
        int moved = 0;
        for (int entry = 0; entry < colours; ++entry) {
            if ((entry & 0x1f) == 0) retrace();
            for (int c = 0; c < 3; ++c) {
                auto& value = dac[static_cast<std::size_t>(entry) * 3 + static_cast<std::size_t>(c)];
                if (target[static_cast<std::ptrdiff_t>(entry) * 3 + c] > value && value <= 0x3d) {
                    value = static_cast<std::uint8_t>(value + 2);
                    ++moved;
                }
            }
        }
        if (moved == 0) return;
    }
}

void fade_out_colours(std::vector<std::uint8_t>& dac, int colours, const std::function<void()>& retrace) {
    for (;;) {
        int left = 0;
        for (int entry = 0; entry < colours; ++entry) {
            if ((entry & 0x1f) == 0) retrace();
            const std::uint8_t first = dac[static_cast<std::size_t>(entry) * 3];
            for (int c = 0; c < 3; ++c) {
                auto& value = dac[static_cast<std::size_t>(entry) * 3 + static_cast<std::size_t>(c)];
                value = lower_by_4(value);
                left |= first << 8 | value;
            }
        }
        if (left == 0) return;
    }
}

}  // namespace systems
