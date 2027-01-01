// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "systems/year_screen.hpp"

#include "core/timer.hpp"
#include "systems/demo.hpp"
#include "systems/text_page.hpp"

namespace systems {
namespace {

constexpr std::uint16_t kCheer = 0x28ca, kStillWorking = 0x28d6, kCheerEnd = 0x28f2, kProgrammed = 0x28f6, kEnjoy = 0x291b;
constexpr std::uint16_t kFirstRow = 0x960, kSecondBlock = 0x1680, kLineGap = 0x1e0;
constexpr std::uint16_t kTextColours = 0x287e;
constexpr int kColourBytes = 48;

}  // namespace

void draw_year_screen(const core::State& s, const core::ProgramData& data, core::Video& video, int year) {
    TextPage page(s, data, video);
    page.clear();
    page.at(5, kFirstRow);
    page.text(kCheer);
    page.at(0, kFirstRow);
    page.move_down(kLineGap);
    page.text(kStillWorking);
    page.number(static_cast<std::uint16_t>(year));
    page.text(kCheerEnd);
    page.at(1, kSecondBlock);
    page.text(kProgrammed);
    page.at(3, kSecondBlock);
    page.move_down(kLineGap);
    page.text(kEnjoy);
}

std::vector<std::uint8_t> text_colours(const core::ProgramData& data) {
    std::vector<std::uint8_t> colours(kColourBytes);
    for (int i = 0; i < kColourBytes; ++i) colours[static_cast<std::size_t>(i)] = data.byte(static_cast<std::uint16_t>(kTextColours + i));
    return colours;
}

void YearWait::begin(const core::State& s, const core::ProgramData& data, core::Video& video, int year) {
    draw_year_screen(s, data, video, year);
    colours_ = text_colours(data);
}

bool YearWait::step(core::State& s, const core::ProgramData& data, core::Video& video) {
    constexpr std::uint16_t kF4 = 0x2832;
    read_input(s);
    core::advance_timer(s, 1);
    const bool held = s.input_fire != 0 || s.records.b(kF4) != 0;
    key_down_ = key_down_ || held;
    if (held || !key_down_) return true;
    colours_.clear();
    TextPage(s, data, video).clear();
    return false;
}

}  // namespace systems
