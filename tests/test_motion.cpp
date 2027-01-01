// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include <doctest.h>

#include <cmath>

#include "presentation/motion.hpp"

namespace {

using presentation::placed;

// The pages in turn, as the window takes them, and the placing t of the way to the last.
presentation::Placement moving(const std::vector<systems::SceneLayers>& pages, double t, int scale) {
    presentation::SpriteMoves moves;
    moves.start(pages.front());
    for (std::size_t i = 1; i < pages.size(); ++i) moves.next(pages[i]);
    return presentation::placed_between(pages[pages.size() - 2], pages.back(), t, scale, moves);
}

systems::SceneLayers page_at(int view_x, int view_y) {
    systems::SceneLayers page;
    page.view_x = view_x;
    page.view_y = view_y;
    return page;
}

// A sprite whose frame hangs from its record by (hot_x, hot_y): its corner is the record's place less that.
void add_sprite(systems::SceneLayers& page, std::uint16_t slot, int left, int top, int hot_x = 0, int hot_y = 0) {
    systems::LayerSprite sprite;
    sprite.slot = slot;
    sprite.left = left;
    sprite.top = top;
    sprite.in_world = true;
    sprite.world_x = left + page.view_x + hot_x;
    sprite.world_y = top + page.view_y + hot_y;
    page.sprites.push_back(sprite);
}

}  // namespace

TEST_CASE("a page placed alone is its own places, scaled") {
    systems::SceneLayers page = page_at(160, 40);
    add_sprite(page, 0x4f1c, 100, 50);
    systems::LayerFront front;
    front.x = 32;
    front.y = 16;
    page.fronts.push_back(front);
    const presentation::Placement at = placed(page, 3);
    CHECK(at.view_x == 480);
    CHECK(at.view_y == 120);
    CHECK(at.sprites.at(0) == std::make_pair(300, 150));
    CHECK(at.fronts.at(0) == std::make_pair(96, 48));
    CHECK(at.pixels_x == 0);
    CHECK(at.pixels_y == 0);
}

TEST_CASE("half way, the view and a sprite whose record moved are half way in the world") {
    systems::SceneLayers from = page_at(0, 0);
    add_sprite(from, 0x4f1c, 100, 50);
    systems::SceneLayers to = page_at(16, 0);
    add_sprite(to, 0x4f1c, 92, 50);  // 108 in the world: 8 on
    const presentation::Placement at = moving({from, to}, 0.5, 4);
    CHECK(at.view_x == 32);
    CHECK(at.sprites.at(0) == std::make_pair(104 * 4 - 32, 200));
    CHECK(at.pixels_x == 32);  // what's ORed in stays with the world
}

TEST_CASE("what stands still in the world stands still against the tiles") {
    systems::SceneLayers from = page_at(0, 0);
    systems::SceneLayers to = page_at(16, 0);
    systems::LayerFront front;
    front.x = 64 - 16;  // the tile at world 64, on the next page
    to.fronts.push_back(front);
    for (const double t : {0.1, 0.33, 0.5, 0.77}) {
        const presentation::Placement at = moving({from, to}, t, 3);
        CHECK(at.fronts.at(0).first + at.view_x == 64 * 3);
    }
}

TEST_CASE("a frame of another size moves its corner, not the sprite") {
    // The tiger on level 1: frame 314, 24 wide, then 315, 32 wide, the record 1 pixel on.
    systems::SceneLayers from = page_at(0, 0);
    add_sprite(from, 0x4fd0, 216, 114, 12, 30);
    systems::SceneLayers to = page_at(0, 0);
    add_sprite(to, 0x4fd0, 211, 115, 16, 29);
    for (const double t : {0.0, 0.25, 0.5, 0.75, 1.0}) {
        const presentation::Placement at = moving({from, to}, t, 4);
        // The record goes from 228 to 227; the new frame hangs 16 left of it. Its foot stays at 144.
        CHECK(at.sprites.at(0).first == static_cast<int>(std::lround((211 + (228 - 227) * (1.0 - t)) * 4)));
        CHECK(at.sprites.at(0).second == 115 * 4);
    }
}

TEST_CASE("a frame the program places by moving its record moves by its corner") {
    // Level 3's boss: frame 416, 32 by 59, then 413, 40 by 24; the record jumps 15 across and 37 up, the corner 11 and 2.
    systems::SceneLayers from = page_at(0, 0);
    add_sprite(from, 0x5648, 292, 67, 8, 53);
    systems::SceneLayers to = page_at(0, 0);
    add_sprite(to, 0x5648, 303, 65, 12, 18);
    for (const double t : {0.0, 0.5, 1.0}) {
        const presentation::Placement at = moving({from, to}, t, 2);
        CHECK(at.sprites.at(0).first == static_cast<int>(std::lround((303 - 11 * (1.0 - t)) * 2)));
        CHECK(at.sprites.at(0).second == static_cast<int>(std::lround((65 + 2 * (1.0 - t)) * 2)));
    }
}

TEST_CASE("a record showing things in turn isn't moved between them") {
    // Level 9's boss: one record at two places 46 apart, a page each; and a sprite bobbing 2 pixels.
    systems::SceneLayers first = page_at(0, 0);
    add_sprite(first, 0x5648, 100, 100);
    add_sprite(first, 0x5690, 50, 50);
    systems::SceneLayers second = page_at(0, 0);
    add_sprite(second, 0x5648, 83, 146);
    add_sprite(second, 0x5690, 50, 52);
    systems::SceneLayers third = page_at(0, 0);
    add_sprite(third, 0x5648, 100, 100);
    add_sprite(third, 0x5690, 50, 50);
    const presentation::Placement turns = moving({first, second, third}, 0.0, 1);
    CHECK(turns.sprites.at(0) == std::make_pair(100, 100));
    CHECK(turns.sprites.at(1) == std::make_pair(50, 50));
    const presentation::Placement glides = moving({second, third}, 0.0, 1);  // not knowing the page before, it would move
    CHECK(glides.sprites.at(0) == std::make_pair(83, 146));
}

TEST_CASE("a new frame far off, from standing, is a new pose, not a move") {
    // The level 3 boss's part: frame 413 held, then 419, 45 across and 7 down. A thrown thing turning as it flies moves on.
    systems::SceneLayers first = page_at(0, 0);
    add_sprite(first, 0x5690, 100, 100);
    add_sprite(first, 0x4f76, 10, 10);
    first.sprites[0].frame = 413;
    first.sprites[1].frame = 67;
    systems::SceneLayers second = first;
    second.sprites[1].left = second.sprites[1].world_x = 34;
    systems::SceneLayers third = page_at(0, 0);
    add_sprite(third, 0x5690, 145, 107);
    add_sprite(third, 0x4f76, 58, 10);
    third.sprites[0].frame = 419;
    third.sprites[1].frame = 68;
    const presentation::Placement at = moving({first, second, third}, 0.0, 1);
    CHECK(at.sprites.at(0) == std::make_pair(145, 107));
    CHECK(at.sprites.at(1) == std::make_pair(34, 10));
}

TEST_CASE("the frame placed on the screen moves by its place there") {
    systems::SceneLayers from = page_at(0, 0);
    add_sprite(from, 0x5000, 100, 20);
    from.sprites.back().in_world = false;
    systems::SceneLayers to = page_at(16, 0);
    add_sprite(to, 0x5000, 104, 20);
    to.sprites.back().in_world = false;
    CHECK(moving({from, to}, 0.5, 2).sprites.at(0) == std::make_pair(204, 40));
}

TEST_CASE("a sprite jumps if its record was far, new, or drawn twice") {
    systems::SceneLayers from = page_at(0, 0);
    add_sprite(from, 0x5000, 10, 10);
    add_sprite(from, 0x5012, 10, 10);
    add_sprite(from, 0x5012, 30, 10);
    systems::SceneLayers to = page_at(0, 0);
    add_sprite(to, 0x5000, 10 + presentation::kFarthestMove + 1, 10);
    add_sprite(to, 0x5012, 20, 10);
    add_sprite(to, 0x5024, 40, 10);
    add_sprite(to, 0xffff, 50, 10);
    const presentation::Placement at = moving({from, to}, 0.5, 2);
    CHECK(at.sprites.at(0).first == (10 + presentation::kFarthestMove + 1) * 2);
    CHECK(at.sprites.at(1).first == 40);
    CHECK(at.sprites.at(2).first == 80);
    CHECK(at.sprites.at(3).first == 100);
}

TEST_CASE("the next page follows on unless the view jumped") {
    CHECK(presentation::follows(page_at(0, 0), page_at(16, 15)));
    CHECK(presentation::follows(page_at(0, 0), page_at(presentation::kFarthestMove, 0)));
    CHECK_FALSE(presentation::follows(page_at(0, 0), page_at(presentation::kFarthestMove + 1, 0)));
    CHECK_FALSE(presentation::follows(page_at(0, 600), page_at(0, 0)));
}

namespace {
systems::Tile tile_filled(std::uint8_t colour) {
    systems::LayerTile tile;
    tile.colour.fill(colour);
    return systems::shared_tile(tile);
}
}  // namespace

TEST_CASE("a view between two pages has both pages' tiles, the next page's first") {
    systems::SceneLayers from = page_at(0, 0);
    from.tiles[{0, 0}] = tile_filled(1);
    from.tiles[{1, 0}] = tile_filled(2);
    systems::SceneLayers to = page_at(16, 0);
    to.tiles[{1, 0}] = tile_filled(3);
    to.tiles[{2, 0}] = tile_filled(4);
    presentation::add_tiles_from(from, to);
    CHECK(to.tiles.size() == 3);
    CHECK(to.tiles.at({0, 0})->colour[0] == 1);
    CHECK(to.tiles.at({1, 0})->colour[0] == 3);
}
