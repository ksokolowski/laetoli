// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <utility>
#include <vector>

#include "core/map.hpp"
#include "core/program_data.hpp"
#include "core/state.hpp"
#include "core/video.hpp"
#include "doctest.h"
#include "systems/draw_frame.hpp"
#include "systems/enemy.hpp"
#include "systems/enemy_records.hpp"
#include "systems/entities.hpp"
#include "systems/pickup_trace.hpp"
#include "systems/scene_draw.hpp"
#include "systems/scene_layers.hpp"
#include "systems/sprites.hpp"

namespace {

constexpr std::uint16_t px(int tile) { return static_cast<std::uint16_t>(tile * 16); }

core::State at_camera(int col, int row) {
    core::State s;
    s.camera_col = static_cast<std::uint16_t>(col);
    s.camera_row = static_cast<std::uint16_t>(row);
    return s;
}

systems::SceneLayers layers(int view_x, int view_y, int wide, int tall, int pan_x, int pan_y) {
    systems::SceneLayers out;
    out.view_x = view_x;
    out.view_y = view_y;
    out.wide = wide;
    out.tall = tall;
    out.pan_x = pan_x;
    out.pan_y = pan_y;
    return out;
}

}  // namespace

TEST_CASE("spawning: the game's own view reaches two columns and rows past it") {
    const core::State s = at_camera(0x10, 0x10);
    CHECK(systems::near_view(s, px(0x0e), px(0x10)));
    CHECK_FALSE(systems::near_view(s, px(0x0d), px(0x10)));
    CHECK(systems::near_view(s, px(0x10 + 0x16), px(0x10)));
    CHECK_FALSE(systems::near_view(s, px(0x10 + 0x17), px(0x10)));
    CHECK(systems::near_view(s, px(0x10), px(0x0e)));
    CHECK_FALSE(systems::near_view(s, px(0x10), px(0x0d)));
    CHECK(systems::near_view(s, px(0x10), px(0x10 + 0xd)));
    CHECK_FALSE(systems::near_view(s, px(0x10), px(0x10 + 0xe)));
}

TEST_CASE("spawning: the wider view takes in the tiles the picture adds") {
    core::State s = at_camera(0x10, 0x10);
    s.spawn_view = {3, 5, 2, 4};
    CHECK(systems::near_view(s, px(0x10 - 5), px(0x10)));
    CHECK_FALSE(systems::near_view(s, px(0x10 - 6), px(0x10)));
    CHECK(systems::near_view(s, px(0x10 + 0x16 + 5), px(0x10)));
    CHECK_FALSE(systems::near_view(s, px(0x10 + 0x16 + 6), px(0x10)));
    CHECK(systems::near_view(s, px(0x10), px(0x10 - 4)));
    CHECK_FALSE(systems::near_view(s, px(0x10), px(0x10 - 5)));
    CHECK(systems::near_view(s, px(0x10), px(0x10 + 0xd + 4)));
    CHECK_FALSE(systems::near_view(s, px(0x10), px(0x10 + 0xd + 5)));
}

TEST_CASE("widescreen spawn: no extra when the picture is the game's own size") {
    const core::SpawnView surplus = systems::view_surplus(layers(0x100, 0x100, 320, 176, 0, 0));
    CHECK(surplus.left == 0);
    CHECK(surplus.right == 0);
    CHECK(surplus.up == 0);
    CHECK(surplus.down == 0);
}

TEST_CASE("widescreen spawn: the picture's extra is counted in whole tiles") {
    const core::SpawnView across = systems::view_surplus(layers(0x100, 0x100, 466, 176, -73, 0));
    CHECK(across.left == 5);
    CHECK(across.right == 5);
    CHECK(across.up == 0);
    CHECK(across.down == 0);
    const core::SpawnView taller = systems::view_surplus(layers(0x100, 0x100, 320, 236, 0, -30));
    CHECK(taller.left == 0);
    CHECK(taller.right == 0);
    CHECK(taller.up == 2);
    CHECK(taller.down == 2);
}

TEST_CASE("widescreen spawn: at the map's start the spare is on the right") {
    const core::SpawnView surplus = systems::view_surplus(layers(0, 0, 466, 236, 0, 0));
    CHECK(surplus.left == 0);
    CHECK(surplus.right == 10);
    CHECK(surplus.up == 0);
    CHECK(surplus.down == 4);
}

TEST_CASE("widescreen spawn: the spare is counted where the picture put it") {
    const core::SpawnView surplus = systems::view_surplus(layers(0, 0, 365, 181, -45, 0));
    CHECK(surplus.left == 3);
    CHECK(surplus.right == 0);
}

TEST_CASE("unload: the wider view keeps an enemy past the original's reach") {
    std::array<std::uint8_t, 0x10000> data_bytes{};
    std::array<std::uint8_t, 0x10000> map_bytes{};
    core::State s;
    s.player_x = 0x1000;
    s.player_y = 0x1000;
    const core::ProgramData data(data_bytes.data());
    const core::MapView map(map_bytes.data());
    const systems::Enemy e(s, data, map, systems::entity::kEnemies);
    s.records.set_w(systems::entity::kEnemies + systems::entity::kFrame, 0x100);
    s.records.set_b(systems::entity::kEnemies + systems::entity::kMode, 1);
    s.records.set_b(systems::entity::kEnemies + systems::entity::kFlags, 0);
    s.records.set_w(systems::entity::kEnemies + systems::entity::kSpawn, 0x6000);
    const auto near_edge = static_cast<std::uint16_t>(s.player_x + 0x141);
    s.records.set_w(systems::entity::kEnemies, near_edge);
    s.records.set_w(systems::entity::kEnemies + systems::entity::kY, s.player_y);
    systems::unload_if_far(e, near_edge, s.player_y);
    CHECK(s.records.w(systems::entity::kEnemies + systems::entity::kFrame) == systems::entity::kNone);

    s.records.set_w(systems::entity::kEnemies + systems::entity::kFrame, 0x100);
    s.spawn_view = {5, 5, 0, 0};
    systems::unload_if_far(e, near_edge, s.player_y);
    CHECK(s.records.w(systems::entity::kEnemies + systems::entity::kFrame) == 0x100);

    const auto past_it = static_cast<std::uint16_t>(s.player_x + 0x140 + 10 * 16 + 1);
    systems::unload_if_far(e, past_it, s.player_y);
    CHECK(s.records.w(systems::entity::kEnemies + systems::entity::kFrame) == systems::entity::kNone);
}

namespace {

constexpr std::uint16_t kBonuses = 0x8f1d;

// A level with nothing in it: every sprite slot, bonus and platform empty, and one page being drawn.
struct EmptyLevel {
    std::vector<std::uint8_t> segment = std::vector<std::uint8_t>(0x10000);
    core::ProgramData data{segment.data()};
    std::unique_ptr<core::Video> video = std::make_unique<core::Video>();
    core::State s = at_camera(0x10, 0x10);

    EmptyLevel() {
        video->sprite_at.resize(8);
        video->scene.begin_page(0, {});
        s.video = video.get();
        s.sprite_frame = 0xffff;
        s.weapon_frame = 0xffff;
        systems::clear_sprites_after_player(s);
        for (int i = 0; i < 0x46; ++i) s.records.set_w(static_cast<std::uint16_t>(kBonuses + i * 7 + 4), 0xffff);
        for (core::Platform& p : s.platforms) p.set_word(4, 0xffff);
    }
    void bonus(int i, int col, int row) {
        const auto b = static_cast<std::uint16_t>(kBonuses + i * 7);
        s.records.set_w(b, px(col));
        s.records.set_w(static_cast<std::uint16_t>(b + 2), px(row));
        s.records.set_w(static_cast<std::uint16_t>(b + 4), 1);
    }
    std::vector<core::SceneOp> margin() const {
        std::vector<core::SceneOp> out;
        for (const core::SceneOp& op : video->scene.pages[video->scene.drawing].ops) {
            if (op.margin) out.push_back(op);
        }
        return out;
    }
};

}  // namespace

TEST_CASE("a wider picture's margin has the bonuses and platforms the game doesn't list, whatever the spawn, and the game's picture has none") {
    EmptyLevel level;
    level.bonus(0, 0x10 - 3, 0x14);  // three tiles left of the view
    level.bonus(1, 0x10 - 12, 0x14);  // past the picture
    level.bonus(2, 0x10 + 4, 0x14);  // in the view: the game's to list or not
    level.s.platforms[0].set_word(0, px(0x10 + 0x14 + 4));  // four tiles right of the view
    level.s.platforms[0].set_word(2, px(0x14));
    level.s.platforms[0].set_word(4, 2);
    systems::mark_sprites(level.s, level.data);
    CHECK(level.margin().empty());
    level.s.spawn_view = {3, 5, 2, 4};  // the spawn alone: the picture shows no more
    systems::mark_sprites(level.s, level.data);
    CHECK(level.margin().empty());

    level.s.spawn_view = {};
    level.s.picture_view = {3, 5, 2, 4};  // the game's own spawn, as in the demo, and a wider picture
    systems::mark_sprites(level.s, level.data);
    const std::vector<core::SceneOp> margin = level.margin();
    REQUIRE(margin.size() == 2);
    CHECK(margin[0].slot == kBonuses);
    CHECK(margin[0].left == -3 * 16);
    CHECK(margin[0].in_world);
    CHECK(margin[1].slot == 0x9107);
    CHECK(margin[1].frame == 2);
    CHECK(margin[1].left == 0x140 + 4 * 16);
    CHECK(margin[1].world_y == px(0x14) - 2);  // not carrying the player: two up
}

TEST_CASE("a sprite slot the game leaves undrawn past the view is in the margin, with its record unchanged") {
    EmptyLevel level;
    constexpr std::uint16_t kSlot = 0x4f2e;  // the first after the player's
    level.s.records.set_w(kSlot, px(0x10 + 0x14 + 2));
    level.s.records.set_w(static_cast<std::uint16_t>(kSlot + 2), px(0x14));
    level.s.records.set_w(static_cast<std::uint16_t>(kSlot + 4), 3);
    level.s.picture_view = {3, 5, 2, 4};
    systems::mark_sprites(level.s, level.data);
    const std::vector<core::SceneOp> margin = level.margin();
    REQUIRE(margin.size() == 1);
    CHECK(margin[0].slot == kSlot);
    CHECK(margin[0].frame == 3);
    CHECK(level.s.records.w(static_cast<std::uint16_t>(kSlot + 4)) == 3);  // not marked as on screen: the game sees what it always did
}

TEST_CASE("the pickup trace says whether the game drew a moving pickup and whether the margin has it") {
    EmptyLevel level;
    level.video->sprite_at.resize(0x70);  // up to the food's frame
    constexpr std::uint16_t kPickup = systems::entity::kPickups;
    level.s.records.set_w(kPickup, px(0x10 - 3));  // three tiles left of the view
    level.s.records.set_w(static_cast<std::uint16_t>(kPickup + 2), px(0x14));
    level.s.records.set_w(static_cast<std::uint16_t>(kPickup + 4), 0x6f);
    level.s.records.set_w(static_cast<std::uint16_t>(kPickup + 0xc), 0x50);
    const core::PageScene& page = level.video->scene.pages[level.video->scene.drawing];
    systems::mark_sprites(level.s, level.data);
    CHECK(systems::pickup_lines(level.s, &page, 7) == "step=7 frame=1 slot=0 kind=111 x=208 y=320 life=80 blink=0 camera=16,16 drawn=0 margin=0\n");

    level.s.picture_view = {3, 5, 2, 4};
    systems::mark_sprites(level.s, level.data);
    CHECK(systems::pickup_lines(level.s, &page, 8) == "step=8 frame=2 slot=0 kind=111 x=208 y=320 life=80 blink=0 camera=16,16 drawn=0 margin=1\n");

    level.s.records.set_w(kPickup, px(0x10 + 4));  // in the view
    level.video->scene.begin_page(0, {});
    systems::mark_sprites(level.s, level.data);
    const std::string line = systems::pickup_lines(level.s, &page, 9);
    CHECK(line.find("drawn=1 margin=0") != std::string::npos);
    CHECK(systems::pickup_lines(level.s, nullptr, 9) == line);
}

namespace {

constexpr std::uint16_t kFrontFlags = 0x805e;  // a tile's flags; 0x40 is drawn again over sprites
constexpr std::uint8_t kFront = 7, kPlain = 8;

// EmptyLevel with a map, two kinds of tile, and one sprite slot wholly right of the view, its foot on row 0x14's top.
struct FrontLevel : EmptyLevel {
    std::vector<std::uint8_t> map_bytes = std::vector<std::uint8_t>(0x10000);
    core::MapView map{map_bytes.data()};
    static constexpr std::uint16_t kSlot = 0x4f2e;

    FrontLevel() {
        segment[kFrontFlags + kFront] = 0x40;
        video->front_tiles.resize(0x10000);
        s.picture_view = {3, 5, 2, 4};
        s.view_tile_flags = 0;  // the view has no front tile: the game's pass does nothing
    }
    void sprite_at(int col, int row) {
        s.records.set_w(kSlot, px(col));
        s.records.set_w(static_cast<std::uint16_t>(kSlot + 2), px(row));
        s.records.set_w(static_cast<std::uint16_t>(kSlot + 4), 3);
    }
    void tile(int col, int row, std::uint8_t t) { map.set(static_cast<std::uint16_t>(row << 8 | col), t); }
    std::vector<core::SceneOp> fronts() const {
        std::vector<core::SceneOp> out;
        for (const core::SceneOp& op : video->scene.pages[video->scene.drawing].ops) {
            if (op.kind == core::SceneOp::Kind::Front) out.push_back(op);
        }
        return out;
    }
};

}  // namespace

TEST_CASE("a margin sprite has the front tiles cs:3779 would draw over it in the view, but none that touches the view") {
    FrontLevel level;
    level.sprite_at(0x10 + 0x15, 0x14);  // the view is columns 0x10 to 0x23
    level.tile(0x23, 0x13, kFront);       // in the view: the game's picture, left alone
    level.tile(0x24, 0x13, kFront);
    level.tile(0x26, 0x12, kFront);
    level.tile(0x25, 0x11, kPlain);       // not a front tile
    level.tile(0x25, 0x14, kFront);       // below the rows cs:3779 takes for a foot on a tile's top
    level.tile(0x27, 0x13, kFront);       // past its columns
    systems::mark_sprites(level.s, level.data);
    systems::draw_front_over_sprites(level.s, level.data, level.map);
    const std::vector<core::SceneOp> fronts = level.fronts();
    REQUIRE(fronts.size() == 2);
    CHECK(fronts[0].map_position == 0x1324);
    CHECK(fronts[1].map_position == 0x1226);
    for (const core::SceneOp& f : fronts) {
        CHECK(f.margin);
        CHECK(f.map_byte == kFront);
        CHECK(f.camera_col == 0x10);
        CHECK(f.camera_row == 0x10);
    }
    CHECK(level.video->scene.pages[level.video->scene.drawing].ops.back().kind == core::SceneOp::Kind::Front);  // over the sprite
}

TEST_CASE("with no wider picture, a sprite past the view gets no front tiles") {
    FrontLevel level;
    level.s.picture_view = {};
    level.sprite_at(0x10 + 0x15, 0x14);
    level.tile(0x24, 0x13, kFront);
    systems::mark_sprites(level.s, level.data);
    systems::draw_front_over_sprites(level.s, level.data, level.map);
    CHECK(level.fronts().empty());
}

TEST_CASE("front tiles over a margin sprite are the picture's alone: the page drawn back from its scene is unchanged") {
    FrontLevel level;
    level.video->scene.begin_page(0x2000, {});
    level.s.back_page = 0x2000;
    level.sprite_at(0x10 + 0x15, 0x14);
    level.tile(0x24, 0x13, kFront);
    level.tile(0x26, 0x12, kFront);
    for (std::size_t i = 0; i < level.video->front_tiles.size(); ++i) level.video->front_tiles[i] = 0xff;
    systems::mark_sprites(level.s, level.data);
    systems::draw_front_over_sprites(level.s, level.data, level.map);
    REQUIRE(level.fronts().size() == 2);
    auto with = std::make_unique<core::Video>(*level.video);
    REQUIRE(systems::draw_scene(*with, level.data, 0x2000));
    auto without = std::make_unique<core::Video>(*level.video);
    without->scene.pages[without->scene.drawing].ops.clear();
    REQUIRE(systems::draw_scene(*without, level.data, 0x2000));
    for (int plane = 0; plane < core::Planar::kPlanes; ++plane) {
        for (int i = 0; i < 0x10000; ++i) {
            const auto at = static_cast<std::uint16_t>(i);
            if (with->vram.at(plane, at) != without->vram.at(plane, at)) FAIL("plane " << plane << " byte " << i);
        }
    }
}

TEST_CASE("a front tile over a margin sprite is placed past the view, left and right") {
    FrontLevel level;
    level.video->scene.begin_page(0x2000, {0, 3, 0, 0, 0, 0x10, 0x10});
    level.s.back_page = 0x2000;
    level.s.fine_y = 3;
    level.sprite_at(0x10 + 0x15, 0x14);
    level.tile(0x24, 0x13, kFront);  // right
    level.s.records.set_w(static_cast<std::uint16_t>(FrontLevel::kSlot + 0x12), px(0x10 - 2));  // the next slot, left
    level.s.records.set_w(static_cast<std::uint16_t>(FrontLevel::kSlot + 0x12 + 2), px(0x14));
    level.s.records.set_w(static_cast<std::uint16_t>(FrontLevel::kSlot + 0x12 + 4), 3);
    level.tile(0x0d, 0x12, kFront);
    systems::mark_sprites(level.s, level.data);
    systems::draw_front_over_sprites(level.s, level.data, level.map);
    systems::LayerImages images;
    systems::SceneLayers layers;
    REQUIRE(systems::scene_layers(*level.video, level.data, 0x2000, images, layers));
    REQUIRE(layers.fronts.size() == 2);
    std::vector<std::pair<int, int>> at;
    for (const systems::LayerFront& f : layers.fronts) at.emplace_back(f.x, f.y);
    CHECK(std::find(at.begin(), at.end(), std::make_pair(0x14 * 16, 3 * 16 - 3)) != at.end());
    CHECK(std::find(at.begin(), at.end(), std::make_pair(-3 * 16, 2 * 16 - 3)) != at.end());
}

TEST_CASE("a sprite the game draws across the view's edge has the front tiles over it past the view, and none in it") {
    FrontLevel level;
    level.segment[0x7190 + 6] = 32;  // frame 3: 32 wide, 16 tall
    level.segment[0x7191 + 6] = 16;
    level.sprite_at(0x10 + 0x13, 0x14);  // the view's last column: 16 of its 32 past the view
    level.tile(0x22, 0x13, kFront);       // in the view: cs:3779's to draw
    level.tile(0x24, 0x13, kFront);
    level.tile(0x24, 0x11, kFront);
    systems::mark_sprites(level.s, level.data);
    systems::draw_front_over_sprites(level.s, level.data, level.map);
    const std::vector<core::SceneOp> fronts = level.fronts();
    REQUIRE(fronts.size() == 2);
    CHECK(fronts[0].map_position == 0x1324);
    CHECK(fronts[1].map_position == 0x1124);
    for (const core::SceneOp& f : fronts) CHECK(f.margin);
}

TEST_CASE("a sprite the game draws wholly in the view gets no front tiles past it") {
    FrontLevel level;
    level.segment[0x7190 + 6] = 16;
    level.segment[0x7191 + 6] = 16;
    level.sprite_at(0x10 + 0x13, 0x14);  // 16 wide in the last column: it ends at the view's edge
    level.tile(0x24, 0x13, kFront);
    systems::mark_sprites(level.s, level.data);
    systems::draw_front_over_sprites(level.s, level.data, level.map);
    CHECK(level.fronts().empty());
}
