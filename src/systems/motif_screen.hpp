// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <utility>
#include <vector>

#include "core/game_files.hpp"
#include "core/state.hpp"
#include "core/video.hpp"

namespace systems {

// The screen after the title, cs:96d5 to cs:9ae0: a scrolling pattern with big text, for Beginner or Expert, or for a password.
class MotifScreen {
public:
    // code_of gives a level's code, as the machine's own: cs:932f.
    MotifScreen(const core::GameFiles& files, core::State& s, core::Video& video, std::function<std::uint16_t(int)> code_of, bool asks_for_a_code);

    // A pass, from one retrace to the next. False once it's over.
    bool step();

    const std::vector<std::uint8_t>& picture() const { return picture_; }  // for the window: the planes, from the start, at the fine pan
    const std::vector<std::uint8_t>& colours() const { return colours_; }
    std::uint16_t start() const { return start_; }
    bool past_its_first_pass() const { return !first_; }
    bool asked_for_a_code() const { return asks_for_a_code_; }
    bool code_taken() const { return code_taken_; }
    int level() const { return level_; }
    bool expert() const { return expert_ != 0; }
    // Where the pattern is, in pixels moved since the screen began: the screen's pixel x, y shows the pattern's x + first, y + second.
    std::pair<int, int> pattern_place() const { return {scroll_x_, scroll_y_}; }
    // The screen `width` by `height` pixels, its 320 by 200 in the middle, with the pattern moved by dx, dy from where it is: the file's tile,
    // which the screen shows as it is at pattern_place 0, 0, and which body() keeps repeating every 320 across and 199 down, as it
    // copies a row 0x1f18 bytes on. The text is the screen's, in its shown 312; rows 0 and 199, the ones being copied, are the tile's.
    std::vector<std::uint8_t> wide_page(int width, int height, int dx, int dy) const;
    // cs:96d5 sets the CRTC's horizontal display end to 26h, as the map does: 312 pixels shown, and the column being copied round
    // never is.
    static constexpr int kShownWidth = 312;

private:
    struct WideRow {
        int width;
        int dx;
        int dy;
    };
    void wide_row(int screen_y, WideRow wide, std::uint8_t* out) const;
    void body();
    void page_one();
    void page_two();
    bool leave_held() const;
    bool leave_key();
    void enter_key(std::uint8_t key);
    void reset_entry();
    void scroll();
    void big_text(std::uint16_t at, std::size_t length);
    void draw_glyph(int glyph);
    void draw_picture();
    std::uint8_t program_byte(std::size_t at) const;

    const std::vector<std::uint8_t>& program_;
    core::State& s_;
    core::Video& video_;
    std::function<std::uint16_t(int)> code_of_;
    bool asks_for_a_code_;
    std::vector<std::uint8_t> picture_;
    std::vector<std::uint8_t> pattern_;  // the file's planes 0 and 1, a byte a pixel
    std::vector<std::uint8_t> colours_;
    std::vector<std::uint8_t> shifted_font_;
    std::uint16_t x_ = 0, y_ = 0, old_x_ = 0, old_y_ = 0;
    int scroll_x_ = 0, scroll_y_ = 0;
    std::uint16_t start_ = 0, old_start_ = 0;
    std::uint16_t place_ = 0;
    std::uint8_t spacing_ = 4;
    std::uint8_t wobble_ = 2;
    std::uint16_t shift_at_ = 0;
    bool leaving_ = false;
    bool held_from_title_ = false;
    bool first_ = true;
    int entry_state_ = 0;
    int entered_ = 0;
    int wrong_wait_ = 0;
    std::array<std::uint16_t, 4> words_{};
    std::array<std::uint8_t, 4> shown_{0x5b, 0x5b, 0x5b, 0x5b};
    bool code_taken_ = false;
    int level_ = 0;
    int expert_ = 0;
};

}  // namespace systems
