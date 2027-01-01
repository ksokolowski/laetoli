// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstddef>
#include <cstdint>
#include <deque>
#include <map>
#include <utility>
#include <vector>

#include "systems/scene_layers.hpp"

namespace presentation {

// Enhanced's smooth motion: pictures between one level page and the next, at the display's rate. The game's logic is untouched; only
// where the picture puts each part moves, so replays and gates never see it.

// Where a page's parts go in the picture, in its pixels: the scale times a place on the page, or a place between two pages'.
struct Placement {
    int view_x = 0;  // the world pixel at the game's view's top left
    int view_y = 0;
    int origin_x = 0;  // and at the picture's, which may be bigger (SceneLayers::wide)
    int origin_y = 0;
    std::vector<std::pair<int, int>> sprites;  // each one's top left in the picture, in layers.sprites' order
    std::vector<std::pair<int, int>> fronts;
    int pixels_x = 0;  // how far the ORed pixels move from their places on the page
    int pixels_y = 0;
};

// Further than this, in a page's pixels, and a part jumps rather than moves: a warp, a new life, a record taken by something new.
inline constexpr int kFarthestMove = 48;

// Further than this, with a new frame, and not shown moving at least half as far the page before, and a sprite took a new pose rather
// than moved: it's shown as the page has it.
inline constexpr int kPoseJump = 16;

// How many pages before the last a record's place is looked for in, to see it showing things in turn.
inline constexpr std::size_t kEarlierPages = 2;

// The move each sprite is shown making to a page from the one before, by its record, page by page: a sprite drawn by the same record
// moves, if not far, by its record or, with a new frame, by its record or its corner, whichever moved less. It isn't moved if it's
// nearer where an earlier page had it than where the last did, one record showing things in turn as the level 3 and 9 bosses' parts
// are, or if it took a new pose.
class SpriteMoves {
public:
    using Move = std::pair<int, int>;  // in the world, or on the screen for the frame placed there
    // The next page, which follows on from the last taken.
    void next(const systems::SceneLayers& page);
    // A page that doesn't: nothing moves to it.
    void start(const systems::SceneLayers& page);
    // By record, to the last page taken; a record not here isn't moved.
    const std::map<std::uint16_t, Move>& shown() const { return shown_; }

    // Where a sprite was: its record's place, which the frame hangs from by a hot spot of its own, and its corner, both in the world;
    // or, for the frame placed on the screen, its place there for both.
    struct Seen {
        bool in_world = false;
        int record_x = 0;
        int record_y = 0;
        int corner_x = 0;
        int corner_y = 0;
        std::uint32_t look = 0;  // frame and flip
    };

private:
    std::deque<std::map<std::uint16_t, Seen>> pages_;  // the last first
    std::map<std::uint16_t, Move> shown_;
};

// As on the page.
Placement placed(const systems::SceneLayers& page, int scale);

// t of the way from one page to the next, 0 to 1. The view moves; each sprite by what `moves` shows it making; the rest are where the
// next page has them in the world. Each place is rounded in the world and the view apart, so what stands still in the world stands still
// against the tiles.
Placement placed_between(const systems::SceneLayers& from, const systems::SceneLayers& to, double t, int scale, const SpriteMoves& moves);

// Whether the next page follows on closely enough to move to: the view hasn't jumped.
bool follows(const systems::SceneLayers& from, const systems::SceneLayers& to);

// The tiles of the page before that the next one lacks: a view between the two may show them.
void add_tiles_from(const systems::SceneLayers& from, systems::SceneLayers& to);

}  // namespace presentation
