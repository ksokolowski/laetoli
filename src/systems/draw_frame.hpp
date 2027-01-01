// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <array>
#include <cstdint>

#include "core/map.hpp"
#include "core/program_data.hpp"
#include "core/state.hpp"
#include "core/video.hpp"

namespace systems {

// How cs:26fa treats a sprite this frame. Silhouette is the mask's cut alone, and Flash is its shape in colour 15.
enum class SpriteLook { Normal, Silhouette, Flash };

struct SpriteDraw {
    std::uint16_t frame = 0;  // without its flag bits
    bool flipped = false;
    int left = 0;
    int bottom = 0;
    SpriteLook look = SpriteLook::Normal;
    std::uint16_t slot = 0xffff;  // its record, for the scene
    bool in_world = false;  // and where that is, if the frame hangs from it in the world
    int world_x = 0;
    int world_y = 0;
};

// cs:28b6 on: a sprite on the back page, clipped to the view.
void draw_sprite(core::Video& video, const core::ProgramData& data, std::uint16_t page, const SpriteDraw& sprite);

// A sprite wholly past the view, for a wider picture only: in the scene, not on the page.
void note_margin_sprite(core::Video& video, const SpriteDraw& sprite);

// The status bar's values drawn on a page as they were last shown, over its panel: for drawing a scene back.
void draw_status_shown(core::State& s, const core::ProgramData& data, const core::StatusShown& shown);

// cs:3a27: the view from the circular back copy to the back page.
void copy_view_to_page(const core::State& s, core::Video& video);

// cs:3af2's first pass: the map's top left into the back copy.
// cs:3131: ten rows of black across a page.
void black_band(core::Video& video, std::uint16_t at);
// cs:30c6: one of its steps: bands of black closing from the top and the bottom, two retraces apart.
inline constexpr int kWipeSteps = 9;
inline constexpr int kRevealSteps = 10;
// cs:30c6: bands of black close the page that's showing, showing each step if there's a window to.
void close_view(core::State& s);
// cs:3054: the back page's view opens from the middle.
void open_view(const core::State& s);
// cs:3af2's end, at a level's start.
void open_level_view(const core::State& s);
void wipe_step(core::State& s, int step);
// cs:306a: one step's two pairs of columns, out from the middle.
void reveal_columns(const core::State& s, core::Video& video, int step);
void draw_first_view(core::State& s, const core::ProgramData& data, core::Video& video, core::MapView map);

// A pixel of a chain or the wind: cs:4c15 and cs:39b4 set bits in all four planes.
void or_view_byte(core::Video& video, std::uint16_t at, std::uint8_t bits);

// cs:309b, called across the screen by cs:3054: the back page's view on the page that's showing.
void copy_view_to_front(const core::State& s, core::Video& video);

// cs:454e: the status bar's picture on both pages.
void draw_status_panel(const core::State& s, core::Video& video);

// cs:4803: a number's decimal digits, from the powers at ds:6f5a.
std::array<std::uint8_t, 10> score_digits(std::uint32_t score, const core::ProgramData& data);

// cs:45af: what's changed on the status bar. Its values also get noted when there's nothing to draw on.
void draw_status_bar(core::State& s, const core::ProgramData& data);

// cs:3721: front tiles over the sprites that are behind them. And for a wider picture, notes of those over the sprites in its margin.
void draw_front_over_sprites(core::State& s, const core::ProgramData& data, core::MapView map);

}  // namespace systems
