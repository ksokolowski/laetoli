// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
// A page's tiles in a grid: it must read as the map of places to tiles it took the place of, in that map's order.
#include <cstdint>
#include <map>
#include <stdexcept>
#include <utility>
#include <vector>

#include "doctest.h"
#include "systems/scene_tiles.hpp"

namespace {

systems::Tile numbered(std::uint8_t number) {
    systems::LayerTile tile;
    tile.tile = number;
    return systems::shared_tile(tile);
}

}  // namespace

TEST_CASE("tiles put in any order, past any side, are found by their places and read a column at a time") {
    const std::vector<std::pair<int, int>> places{{5, 5}, {40, -3}, {-20, 12}, {5, 6}, {4, 5}, {41, -3}, {5, -30}, {0, 0}};
    systems::Tiles tiles;
    std::map<std::pair<int, int>, std::uint8_t> same;
    std::uint8_t number = 1;
    for (const std::pair<int, int>& at : places) {
        tiles[at] = numbered(number);
        same[at] = number++;
        // Every one put so far is still where it was, however the grid has grown.
        for (const auto& [where, n] : same) {
            REQUIRE(tiles.count(where) == 1);
            CHECK(tiles.at(where)->tile == n);
        }
    }
    CHECK(tiles.size() == same.size());
    auto expected = same.begin();
    for (const auto& [where, tile] : tiles) {
        REQUIRE(expected != same.end());
        CHECK(where == expected->first);
        CHECK(tile->tile == expected->second);
        ++expected;
    }
    CHECK(expected == same.end());
}

TEST_CASE("a place with no tile isn't one: not counted, not found, not read, and emplace fills only that") {
    systems::Tiles tiles;
    CHECK(tiles.size() == 0);
    CHECK(tiles.begin() == tiles.end());
    tiles.cover(0, 0, 9, 9);
    CHECK(tiles.size() == 0);
    CHECK(tiles.count({3, 3}) == 0);
    CHECK(tiles.find({3, 3}) == tiles.end());
    CHECK(tiles.find({30, 3}) == tiles.end());
    CHECK_THROWS_AS(tiles.at({3, 3}), std::out_of_range);
    CHECK_THROWS_AS(tiles.at({30, 3}), std::out_of_range);
    tiles.emplace({3, 3}, numbered(7));
    tiles.emplace({3, 3}, numbered(8));  // taken already
    CHECK(tiles.at({3, 3})->tile == 7);
    CHECK(tiles.find({3, 3})->second->tile == 7);
    systems::Tiles copy = tiles;
    copy[{3, 3}] = numbered(9);
    CHECK(tiles.at({3, 3})->tile == 7);  // a copy is its own
    CHECK(copy.at({3, 3})->tile == 9);
}

TEST_CASE("read on from a found place, the tiles are the rest of the map's, in its order and at their places") {
    systems::Tiles tiles;
    std::map<std::pair<int, int>, std::uint8_t> same;
    std::uint8_t number = 1;
    for (int c = -3; c < 9; ++c) {
        for (int r = -2; r < 7; ++r) {
            if ((c * 7 + r * 3) % 4 == 0) continue;  // gaps, a column's last and first places among them
            tiles[{c, r}] = numbered(number);
            same[{c, r}] = number++;
        }
    }
    for (auto from = same.begin(); from != same.end(); ++from) {
        auto expected = from;
        for (auto it = tiles.find(from->first); it != tiles.end(); ++it, ++expected) {
            REQUIRE(expected != same.end());
            CHECK(it->first == expected->first);
            CHECK(it->second->tile == expected->second);
        }
        CHECK(expected == same.end());
    }
}
