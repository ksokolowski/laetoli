// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstdint>
#include <vector>

#include "core/planar.hpp"
#include "core/program_data.hpp"
#include "core/state.hpp"

namespace systems {

// cs:447d's change of mode, which clears the card.
void clear_video_memory(core::Video& video);

// cs:9520: the world map between levels, with a marker for the level coming, panned across a pixel at a time. Each step is one
// of the screen's retraces. Fire ends it early.
class MapScreen {
public:
    MapScreen(core::State& s, const core::ProgramData& data, const std::vector<std::uint8_t>& file, core::Video& video, int marker_place = -1);

    // cs:95fb sets the CRTC's horizontal display end to 26h: 39 of the 40 byte columns shown. The 41st byte a pan reads, the next
    // row's first, never shows.
    static constexpr int kShownWidth = 312;
    // False once it's over, when nothing's changed.
    bool step();
    // The page as the screen shows it: the planes from start() at pan(), and nothing past kShownWidth.
    core::IndexedFrame page() const;
    // The whole image, 640 by 200, as the screen shows it: a row lower, as each column's copied (cs:9662), and its last row 0.
    std::vector<std::uint8_t> image_rows() const;
    // The image's pixel at the screen's left edge: the pan less 320, as the screen shows the columns copied up to the pan.
    int screen_left() const { return x_ - core::IndexedFrame::kWidth; }
    static constexpr int kImagePixels = 640;
    std::uint16_t start() const { return static_cast<std::uint16_t>((x_ >> 3) & 0x1fff); }
    int pan() const { return x_ & 7; }
    const std::vector<std::uint8_t>& palette() const { return palette_; }

private:
    void draw_marker(const core::ProgramData& data, const core::Video& video, int level);
    void copy_column(int column);

    core::State& s_;
    core::Video& video_;
    std::vector<std::uint8_t> image_;
    std::vector<std::uint8_t> palette_;
    int x_ = 8;
    int hold_ = 0x46;
    bool over_ = false;
};

}  // namespace systems
