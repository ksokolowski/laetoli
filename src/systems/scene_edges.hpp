// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
// A wider or taller picture past the map the camera can show: lines that repeat go on, and over the map's top the level's own
// neighbours dress it. `widen`'s own.
#pragma once

#include <functional>
#include <utility>

#include "systems/scene_layers.hpp"

namespace systems {

inline int floor16(int v) { return v >= 0 ? v / kTilePixels : -((-v + kTilePixels - 1) / kTilePixels); }

// The cells a picture covers.
struct Span {
    int left = 0;
    int right = 0;
    int top = 0;
    int bottom = 0;
};

inline Span span_of(const SceneLayers& out) {
    return {floor16(out.view_x + out.pan_x), floor16(out.view_x + out.pan_x + out.wide - 1), floor16(out.view_y + out.pan_y), floor16(out.view_y + out.pan_y + out.tall - 1)};
}

// What a column past the map's top or bottom is dressed with.
struct Dress {
    const core::Video& video;
    const core::ProgramData& data;
    const MapAt& map;
    const MapNeighbours& next;
    LayerImages& images;
    mutable std::array<std::int8_t, 256> looked{};  // 0 not looked at, 1 open, -1 not

    // Whether a tile is open air: all see-through.
    bool open(std::uint8_t tile) const;
};

// How many lines (`from` to `to`) are patterns at an edge, cell(line, k) being the cell k in from it.
int patterned(const SceneLayers& out, int from, int to, const std::function<std::pair<int, int>(int, int)>& cell);

// Past the map the camera can show, as Olduvai's margins do: a row that's a pattern at the edge goes on, then a column, which with
// none is dressed; anything else stays black.
void continue_past_edges(SceneLayers& out, const Span& in, int columns, int rows, const Dress& with);

}  // namespace systems
