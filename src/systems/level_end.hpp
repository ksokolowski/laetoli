// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include "core/planar.hpp"
#include "core/video.hpp"
#include <cstdint>
#include <optional>

#include "core/program_data.hpp"
#include "core/state.hpp"

namespace systems {

// The summary's letters and digits as the scene has them, on a page of their own with nothing else: for telling what on the real
// page is theirs and what's drawn over them.
core::IndexedFrame tally_text_alone(const core::Video& video);

// What follows a level's exit, from cs:4cba: the screen closes in on the player, who walks into the tally, and off again.
// Each step runs up to the next flip of the pages, so a window can show them as they come.
class LevelEnd {
public:
    LevelEnd(core::State& s, const core::ProgramData& data);

    // False once it's over, when nothing was drawn.
    bool step();
    // How long the page the last step drew stays up.
    double page_seconds() const { return page_seconds_; }
    // The circle the close-in's page shows, on the view, in its pixels: outside it is black. cs:31f4's edges are a quarter of cosines
    // and sines times 64 (ds:7090, ds:6f90), times the radius over 64, so the radius is in pixels. None once the close-in's over.
    struct Circle {
        int x = 0;
        int y = 0;
        int radius = 0;
    };
    std::optional<Circle> closing() const { return circle_; }

private:
    enum class Phase { Close, WalkIn, Greet, Slide, Tally, Leave, Over };

    void close_step();
    void after_close();
    void walk_in_step();
    void greet_step();
    void slide_step();
    void tally_step();
    void leave_step();
    void show_scene(bool with_friends);

    core::State& s_;
    const core::ProgramData& data_;
    Phase phase_ = Phase::Close;
    double page_seconds_ = 0.0;

    std::uint16_t centre_x_ = 0;
    std::uint16_t centre_y_ = 0;
    std::uint16_t first_row_ = 0;
    int radius_ = 0xe6;
    int shrink_ = 4;
    int shrink_timer_ = 0;
    std::optional<Circle> circle_;
};

}  // namespace systems
