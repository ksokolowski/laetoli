// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstdint>
#include <vector>

#include "core/program_data.hpp"
#include "core/state.hpp"
#include "core/video.hpp"

namespace systems {

// cs:240a: from this year on, the program says it's still working, and waits.
inline constexpr int kYearScreenFrom = 0x7cc;

void draw_year_screen(const core::State& s, const core::ProgramData& data, core::Video& video, int year);
std::vector<std::uint8_t> text_colours(const core::ProgramData& data);  // cs:0b92

// The screen and its wait at cs:0bbe: fire or F4 down, then up. It reads through cs:0dc1, so the recorder runs, and overwrites the demo.
class YearWait {
public:
    void begin(const core::State& s, const core::ProgramData& data, core::Video& video, int year);
    bool active() const { return !colours_.empty(); }
    const std::vector<std::uint8_t>& colours() const { return colours_; }
    // A pass of the wait. False once it's over, with the page cleared.
    bool step(core::State& s, const core::ProgramData& data, core::Video& video);

private:
    std::vector<std::uint8_t> colours_;
    bool key_down_ = false;
};

}  // namespace systems
