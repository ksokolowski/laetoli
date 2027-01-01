// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "systems/scene_edges.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <vector>

namespace systems {

bool Dress::open(std::uint8_t tile) const {
    if (looked[tile] == 0) {
        const LayerTile drawn = tile_of(video, data, tile);
        looked[tile] = std::find(drawn.see_through.begin(), drawn.see_through.end(), 0) == drawn.see_through.end() ? 1 : -1;
    }
    return looked[tile] > 0;
}

namespace {

std::size_t index(int x, int y, int width) { return static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x); }

constexpr int kLongestPattern = 6;  // tiles a row's or column's pattern may take to repeat: the castle's bricks take 4 across, 5 down

// The shortest pattern the cells next to an edge repeat with, shown twice, as a wall's, a floor's or a band's are: 0 if none, as
// for an object at the edge. at(k) is the tile k cells in from the edge, or null.
int pattern_at(const std::function<const LayerTile*(int)>& at) {
    for (int p = 1; p <= kLongestPattern; ++p) {
        bool repeats = true;
        for (int k = 0; k < p && repeats; ++k) {
            const LayerTile* near = at(k);
            const LayerTile* far = at(k + p);
            repeats = near != nullptr && far != nullptr && near->tile == far->tile;
        }
        if (repeats) return p;
    }
    return 0;
}

// The cells `from` to `to` past an edge at `edge` (going `step`, 1 or -1), each the tile its place in the pattern has inside: none
// with no pattern.
void continue_line(SceneLayers& out, int edge, int step, int from, int to, const std::function<std::pair<int, int>(int)>& cell) {
    const auto at = [&](int k) {
        const auto found = out.tiles.find(cell(edge - step * k));
        return found != out.tiles.end() ? found->second.get() : nullptr;
    };
    const int p = pattern_at(at);
    if (p == 0) return;
    for (int i = from; i <= to; ++i) {
        const int past = (i - edge) * step;  // 1 for the first cell past the edge
        const Tile tile = out.tiles.at(cell(edge - step * (p - 1 - (past - 1) % p)));
        out.tiles[cell(i)] = tile;
    }
}

}  // namespace

int patterned(const SceneLayers& out, int from, int to, const std::function<std::pair<int, int>(int, int)>& cell) {
    int count = 0;
    for (int line = from; line <= to; ++line) {
        const auto at = [&](int k) {
            const auto found = out.tiles.find(cell(line, k));
            return found != out.tiles.end() ? found->second.get() : nullptr;
        };
        count += pattern_at(at) > 0 ? 1 : 0;
    }
    return count;
}

namespace {

// A column past the map's top or bottom with no pattern there. Over the top, each cell is what the map most often has over the one
// before it, from the map's own tile at the edge, so a cave's ceiling at the map's top goes on up as the rock it is; a tile the map
// has nothing over is repeated.
using Dressed = std::map<std::pair<int, int>, std::uint8_t>;  // the map's tile for each cell dressed past an edge

void dress_column(const SceneLayers& out, const Dress& with, int col, int edge, int step, int cells, Dressed& ids) {
    if (out.tiles.count({col, edge}) == 0) return;
    std::uint8_t tile = with.map(col, edge);
    for (int i = 1; i <= cells; ++i) {
        // Under the map's last row its tile is repeated: ground goes on down as the floor it is, where the map would often have a gap.
        if (step < 0 && with.next.above_known[tile] != 0) tile = with.next.above[tile];
        ids[{col, edge + step * i}] = tile;
    }
}

bool column_patterned(const SceneLayers& out, int col, int edge, int step) {
    return pattern_at([&](int k) {
        const auto found = out.tiles.find({col, edge - step * k});
        return found != out.tiles.end() ? found->second.get() : nullptr;
    }) > 0;
}

// Where the dressing over the map's top stands as a wall beside open air, the map's own edge tile in the row below climbs a cell
// towards the rock, row after row, with open air over it, so a cliff's top slopes on. An edge tile isn't open and has open air most
// often over it.
struct Slope {
    const Dress& with;
    Dressed& ids;
    int cells;

    bool edge(std::uint8_t tile) const { return !with.open(tile) && with.next.above_known[tile] != 0 && with.open(with.next.above[tile]); }
    // The map's tile at a cell: the map's own in its top row, a dressed one's over it, -1 where there's none.
    int at(const Dressed& in, int col, int row) const {
        if (row == 0) return with.map(col, 0);
        const auto found = in.find({col, row});
        return found != in.end() ? found->second : -1;
    }
    // The edge tile a cell of rock takes: the one under the open air beside it, on either side, or -1.
    int climbing(const Dressed& was, int col, int row) const {
        const int here = at(was, col, row);
        if (here < 0 || with.open(static_cast<std::uint8_t>(here)) || edge(static_cast<std::uint8_t>(here))) return -1;
        for (const int side : {1, -1}) {
            const int beside = at(was, col + side, row);
            const int under = at(was, col + side, row + 1);
            if (beside >= 0 && under >= 0 && with.open(static_cast<std::uint8_t>(beside)) && edge(static_cast<std::uint8_t>(under))) return under;
        }
        return -1;
    }
    // A tile at a cell, and over it what the map has over that, to the picture's top.
    void put(int col, int up, std::uint8_t tile) {
        for (int j = up; j <= cells; ++j) {
            ids[{col, -j}] = tile;
            if (with.next.above_known[tile] != 0) tile = with.next.above[tile];
        }
    }
};

void slope_edges(const Dress& with, const Span& in, int cells, Dressed& ids) {
    Slope slope{with, ids, cells};
    for (int up = 1; up <= cells; ++up) {
        // A cell that takes an edge tile was rock and still isn't open, so the cells beside it in this row read as they did.
        for (int col = in.left; col <= in.right; ++col) {
            const int tile = slope.climbing(ids, col, -up);
            if (tile >= 0) slope.put(col, up, static_cast<std::uint8_t>(tile));
        }
    }
}

}  // namespace

// Past the map the camera can show, as Olduvai's margins do: a row that's a pattern at the edge goes on, then a column, which with
// none is dressed from the map's neighbours; anything else stays black. Only the level 10 arena and level 15's opening shaft are
// smaller than a picture; level 1's first cave is at the map's top, and a taller picture's rows go above it.
void continue_past_edges(SceneLayers& out, const Span& in, int columns, int rows, const Dress& with) {
    for (int row = std::max(in.top, 0); row <= std::min(in.bottom, rows - 1); ++row) {
        const auto cell = [row](int col) { return std::make_pair(col, row); };
        if (in.right >= columns) continue_line(out, columns - 1, 1, columns, in.right, cell);
        if (in.left < 0) continue_line(out, 0, -1, in.left, -1, cell);
    }
    Dressed above;
    Dressed below;
    for (int col = in.left; col <= in.right; ++col) {
        const auto cell = [col](int row) { return std::make_pair(col, row); };
        if (in.bottom >= rows) {
            if (column_patterned(out, col, rows - 1, 1)) {
                continue_line(out, rows - 1, 1, rows, in.bottom, cell);
            } else {
                dress_column(out, with, col, rows - 1, 1, in.bottom - rows + 1, below);
            }
        }
        if (in.top < 0) {
            if (column_patterned(out, col, 0, -1)) {
                continue_line(out, 0, -1, in.top, -1, cell);
            } else {
                dress_column(out, with, col, 0, -1, -in.top, above);
            }
        }
    }
    if (!above.empty()) slope_edges(with, in, -in.top, above);
    for (const Dressed* ids : {&below, &above}) {
        for (const auto& [cell, tile] : *ids) out.tiles[cell] = with.images.tile(with.video, with.data, tile);
    }
}

MapNeighbours map_neighbours(const MapAt& map, int columns, int rows) {
    MapNeighbours out;
    out.read = true;
    std::vector<std::uint32_t> over(std::size_t{256} * 256, 0);  // [tile][the one over it]
    for (int row = 1; row < rows; ++row) {
        for (int col = 0; col < columns; ++col) ++over[index(map(col, row - 1), map(col, row), 256)];
    }
    for (int tile = 0; tile < 256; ++tile) {
        std::uint32_t most = 0;
        for (int other = 0; other < 256; ++other) {
            const std::uint32_t count = over[index(other, tile, 256)];
            if (count <= most) continue;
            most = count;
            out.above[static_cast<std::size_t>(tile)] = static_cast<std::uint8_t>(other);
        }
        out.above_known[static_cast<std::size_t>(tile)] = most > 0 ? 1 : 0;
    }
    return out;
}

}  // namespace systems
