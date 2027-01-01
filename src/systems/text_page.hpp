// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstdint>

#include "core/program_data.hpp"
#include "core/state.hpp"
#include "core/video.hpp"

namespace systems {

// cs:0c31 and on: text from the program on the page that's showing, in ALLFONTS's first font.
class TextPage {
public:
    TextPage(const core::State& s, const core::ProgramData& data, core::Video& video) : s_(s), data_(data), video_(video) {}

    void clear() const;  // cs:314a
    void at(std::uint16_t col, std::uint16_t row_bytes) {
        col_ = col;
        row_bytes_ = row_bytes;
    }
    void move_down(std::uint16_t bytes) { row_bytes_ = static_cast<std::uint16_t>(row_bytes_ + bytes); }
    void text(std::uint16_t from);    // a string at this place in the program
    void number(std::uint16_t value);  // cs:0bef

private:
    void character(std::uint8_t c);

    const core::State& s_;
    const core::ProgramData& data_;
    core::Video& video_;
    std::uint16_t col_ = 0;
    std::uint16_t row_bytes_ = 0;
};

}  // namespace systems
