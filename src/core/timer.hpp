// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include "core/state.hpp"
#include "core/word.hpp"

namespace core {

// cs:00e5 sets the timer's divisor to 0x4000.
constexpr double kTicksPerSecond = 1193182.0 / 16384.0;
constexpr int kTicksPerFrame = 3;  // cs:44fb, then cs:1c65

constexpr double ticks_to_seconds(int ticks) { return ticks / kTicksPerSecond; }

// cs:075c, by count, and every fourth tick is the game's clock.
inline void advance_timer(State& s, int ticks) {
    for (int i = 0; i < ticks; ++i) {
        s.timer_ticks = wrap16(s.timer_ticks + 1);
        s.timer_phase = static_cast<std::uint8_t>((s.timer_phase + 1) & 3);
        if (s.timer_phase == 0 && ++s.clock_low == 0) ++s.clock_high;
    }
}

}  // namespace core
