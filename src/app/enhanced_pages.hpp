// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
// The pages Enhanced draws whole, not from layers (enhanced_pages.cpp), as EnhancedView takes them.
#pragma once

#include <algorithm>
#include <cstdint>
#include <utility>
#include <vector>

#include "app/enhanced_view.hpp"
#include "systems/map_screen.hpp"
#include "systems/motif_screen.hpp"

namespace app {

// A page with no layers, upscaled whole: the map, the choice screen, a wipe's, a reveal's or the summary's.
const presentation::Picture& whole_page(const Session& game, const presentation::PictureStyle& style, EnhancedLevel& level, Area area, const PlayText& text);
// The bar under a page with no layers: in the run's face if it's the bar the game's values draw, the page's own otherwise.
const presentation::Picture& bar_of(const Session& game, const core::IndexedFrame& page, const presentation::PictureStyle& style, EnhancedLevel& level, const presentation::StatusHud& hud);
// The map's width in a picture as wide as the area: the screen's 320, or more.
inline int map_width(Area area) { return std::max(area.first, core::IndexedFrame::kWidth); }
// The map image's pixel at the left of a picture as wide as the area.
double map_left(const systems::MapScreen& map, Area area);
// The map's image, kept in the level's strip to pan across.
void set_map_strip(const systems::MapScreen& map, const Session& game, const presentation::PictureStyle& style, EnhancedLevel& level);
// The choice screen as wide as the area, its pattern going on either side, `by` from where it is.
const presentation::Picture& motif_page(const systems::MotifScreen& motif, const std::vector<std::uint8_t>& palette, const presentation::PictureStyle& style, EnhancedLevel& level,
                                        std::pair<int, int> by, Area size);

}  // namespace app
