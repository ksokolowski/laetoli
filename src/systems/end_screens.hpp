// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/game_files.hpp"
#include "core/planar.hpp"
#include "core/program_data.hpp"
#include "core/state.hpp"
#include "core/video.hpp"

namespace systems {

// CASTLE or THEEND: cs:919f's fade in, cs:0bbe's wait, and cs:9286's fade out. It's over when step() says so.
class PictureScreen {
public:
    PictureScreen(const std::vector<std::uint8_t>& file, int colours, core::State& s);

    bool step();
    core::IndexedFrame page() const;
    const std::vector<std::uint8_t>& palette() const { return shown_; }
    double page_seconds() const { return seconds_; }

private:
    struct Colours {
        std::vector<std::uint8_t> dac;
    };

    core::State& s_;
    std::vector<std::uint8_t> picture_;
    std::vector<std::uint8_t> shown_;
    std::vector<Colours> fading_in_;
    std::vector<Colours> fading_out_;
    std::size_t next_ = 0;
    bool key_down_ = false;
    double seconds_ = 0.0;
};

// LEVELH and LEVELI's picture, 640 by 415, in mode 12h's 16 greys: cs:25f6, and Ctrl+Alt+E.
struct BigPicture {
    static constexpr int kWidth = 640;
    static constexpr int kHeight = 480;
    std::vector<std::uint8_t> pixels;
    std::vector<std::uint8_t> palette;
};
BigPicture end_picture(const core::GameFiles& files);
// cs:25c7: Ctrl, Alt and E with nothing else held.
bool end_picture_keys_held(const core::State& s);

// cs:9b23: GAMEOVER's picture rises, with the letters bobbing and things going round. A step is a flip.
class GameOverScreen {
public:
    GameOverScreen(core::State& s, const core::ProgramData& data, const core::GameFiles& files, core::Video& video);

    bool step();
    const std::vector<std::uint8_t>& palette() const { return palette_; }
    bool flipped() const { return flipped_; }
    double page_seconds() const { return seconds_; }
    // What the rise is cut from, as cs:9b23 lays it out behind the pages: 200 rows of colour 0, then GAMEOVER's 200, 320 across.
    const std::vector<std::uint8_t>& strip() const { return strip_; }
    // The strip's row at the top of the page last drawn, which cs:9cc0 moves on one a step to 0xb9, and the rows a page shows of it
    // above the bar.
    int rise() const { return rise_; }
    static constexpr int kRiseRows = 0x1b80 / 0x28;

private:
    bool fade_step();

    core::State& s_;
    const core::ProgramData& data_;
    core::Video& video_;
    std::vector<std::uint8_t> palette_;
    std::vector<std::vector<std::uint8_t>> fading_;
    std::vector<std::uint8_t> strip_;
    int rise_ = 0;
    std::size_t next_fade_ = 0;
    bool flipped_ = false;
    double seconds_ = 0.0;
};

// cs:5237's other half, by way of cs:506c: a new game's score and tallies, back at level 1.
void reset_for_a_new_game(core::State& s);
// cs:012f on: what every way back to the title resets.
void reset_for_the_title(core::State& s);
// cs:2505: who made it, on the page showing.
void draw_credits(const core::State& s, const core::ProgramData& data, core::Video& video);

}  // namespace systems
