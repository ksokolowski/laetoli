// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
// A level from the player's files. Exits 77 without them. Its frames were compared with the original program's (docs/METHOD.md).
#define DOCTEST_CONFIG_IMPLEMENT
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <set>
#include <variant>
#include <vector>

#include "core/game_files.hpp"
#include "core/planar.hpp"
#include "core/word.hpp"
#include "doctest.h"
#include "systems/backdrop_fill.hpp"
#include "systems/draw_frame.hpp"
#include "systems/level.hpp"
#include "systems/map_screen.hpp"
#include "systems/motif_screen.hpp"
#include "systems/scene_layers.hpp"

namespace {
const char* game_dir() { return std::getenv("LAETOLI_GAME_DATA"); }
}

TEST_CASE("a frame is exactly 320 by 200 and holds colour indices") {
    auto opened = core::GameFiles::open(game_dir());
    REQUIRE(std::holds_alternative<core::GameFiles>(opened));
    const auto& files = std::get<core::GameFiles>(opened);
    auto video = std::make_unique<core::Video>();
    systems::Level level = systems::Level::load(files, 0, *video);
    const core::IndexedFrame frame = systems::draw_map(level, {0, 0, 0}, video->vram);
    CHECK(frame.pixels.size() == 320u * 200u);
    bool in_range = true;
    int non_zero = 0;
    for (const auto p : frame.pixels) {
        in_range = in_range && p < 16;
        non_zero += p != 0;
    }
    CHECK(in_range);
    CHECK(non_zero > 1000);
}

TEST_CASE("a picture wider than level 10's arena puts its spare where the bricks go on") {
    auto opened = core::GameFiles::open(game_dir());
    REQUIRE(std::holds_alternative<core::GameFiles>(opened));
    const auto& files = std::get<core::GameFiles>(opened);
    auto video = std::make_unique<core::Video>();
    systems::Level level = systems::Level::load(files, 9, *video);
    systems::SceneLayers layers;
    systems::LayerImages images;
    layers.view_x = 0;
    layers.view_y = 0;
    const auto map = [&](int col, int row) { return level.map_at(static_cast<std::uint16_t>(row), static_cast<std::uint16_t>(col)); };
    systems::widen(*video, level.data(), map, {365, 181, 20, 12}, layers, images);
    const core::SpawnView surplus = systems::view_surplus(layers);
    CHECK(surplus.left == 3);
    CHECK(surplus.right == 0);
}

TEST_CASE("a taller picture's rows go above the view where below is black: level 1's first cave goes on up") {
    auto opened = core::GameFiles::open(game_dir());
    REQUIRE(std::holds_alternative<core::GameFiles>(opened));
    const auto& files = std::get<core::GameFiles>(opened);
    auto video = std::make_unique<core::Video>();
    systems::Level level = systems::Level::load(files, 0, *video);
    systems::SceneLayers layers;
    systems::LayerImages images;
    layers.view_x = 38 * 16;  // the owner's report: camera at column 38, row 0
    layers.view_y = 0;
    const auto map = [&](int col, int row) { return level.map_at(static_cast<std::uint16_t>(row), static_cast<std::uint16_t>(col)); };
    systems::widen(*video, level.data(), map, {336, 186, 256, 49, systems::black_colours(level.palette())}, layers, images);
    const core::SpawnView surplus = systems::view_surplus(layers);
    CHECK(surplus.up == 1);
    CHECK(surplus.down == 0);
    REQUIRE(layers.tiles.count({40, -1}) == 1);
    // The ceiling's rock goes on as the map has it over that tile elsewhere, not as the same tile again.
    const systems::MapNeighbours over = systems::map_neighbours(map, 256, 49);
    REQUIRE(over.above_known[map(40, 0)] != 0);
    CHECK(layers.tiles.at({40, -1})->tile == over.above[map(40, 0)]);
    CHECK(layers.tiles.at({40, -1})->tile != layers.tiles.at({40, 0})->tile);
}

TEST_CASE("over the map's top a cliff's edge slopes on: level 1's first cave in a picture 40 rows taller") {
    auto opened = core::GameFiles::open(game_dir());
    REQUIRE(std::holds_alternative<core::GameFiles>(opened));
    const auto& files = std::get<core::GameFiles>(opened);
    auto video = std::make_unique<core::Video>();
    systems::Level level = systems::Level::load(files, 0, *video);
    systems::SceneLayers layers;
    systems::LayerImages images;
    layers.view_x = 44 * 16;  // the cave's right end, where its rock meets the sky at column 62
    layers.view_y = 0;
    const auto map = [&](int col, int row) { return level.map_at(static_cast<std::uint16_t>(row), static_cast<std::uint16_t>(col)); };
    systems::widen(*video, level.data(), map, {426, 216, 256, 49, systems::black_colours(level.palette())}, layers, images);
    REQUIRE(systems::view_surplus(layers).up == 3);
    const auto open = [&](int col, int row) {
        const systems::LayerTile& tile = *layers.tiles.at({col, row});
        return std::find(tile.see_through.begin(), tile.see_through.end(), 0) == tile.see_through.end();
    };
    const std::uint8_t edge = layers.tiles.at({62, 0})->tile;
    // The edge tile climbs a column towards the rock each row, open air over it and beside it; left of it the rock goes on.
    for (int up = 1; up <= 3; ++up) {
        CAPTURE(up);
        CHECK(layers.tiles.at({62 - up, -up})->tile == edge);
        CHECK(open(63 - up, -up));
        CHECK(!open(61 - up, -up));
    }
    CHECK(open(62, -1));
}

TEST_CASE("off the map's black, the rows stay centred on the view: level 1's start, its spare below too") {
    auto opened = core::GameFiles::open(game_dir());
    REQUIRE(std::holds_alternative<core::GameFiles>(opened));
    const auto& files = std::get<core::GameFiles>(opened);
    auto video = std::make_unique<core::Video>();
    systems::Level level = systems::Level::load(files, 0, *video);
    systems::SceneLayers layers;
    systems::LayerImages images;
    layers.view_x = 0;
    layers.view_y = 30 * 16;
    const auto map = [&](int col, int row) { return level.map_at(static_cast<std::uint16_t>(row), static_cast<std::uint16_t>(col)); };
    systems::widen(*video, level.data(), map, {336, 208, 256, 49, systems::black_colours(level.palette())}, layers, images);
    CHECK(layers.pan_y == -16);
}

TEST_CASE("the colours that look black: 0 and 6 in every level") {
    auto opened = core::GameFiles::open(game_dir());
    REQUIRE(std::holds_alternative<core::GameFiles>(opened));
    const auto& files = std::get<core::GameFiles>(opened);
    auto video = std::make_unique<core::Video>();
    for (int i = 0; i < systems::Level::kCount; ++i) {
        CAPTURE(i);
        CHECK(systems::black_colours(systems::Level::load(files, i, *video).palette()) == 0x41);
    }
}

TEST_CASE("every level loads without reading outside its file") {
    auto opened = core::GameFiles::open(game_dir());
    REQUIRE(std::holds_alternative<core::GameFiles>(opened));
    const auto& files = std::get<core::GameFiles>(opened);
    auto video = std::make_unique<core::Video>();
    for (int i = 0; i < systems::Level::kCount; ++i) {
        CAPTURE(i);
        systems::Level level = systems::Level::load(files, i, *video);
        CHECK(level.palette().size() == 48u);
        (void)systems::draw_map(level, {255, 255, 15}, video->vram);
    }
}

TEST_CASE("the layers carry the bar's values, and the page's own bar, for the HD face") {
    auto opened = core::GameFiles::open(game_dir());
    REQUIRE(std::holds_alternative<core::GameFiles>(opened));
    const auto& files = std::get<core::GameFiles>(opened);
    auto video = std::make_unique<core::Video>();
    systems::Level level = systems::Level::load(files, 0, *video);
    const core::ProgramData data = level.data();

    core::StatusShown shown;
    shown.lives = 9;
    shown.score = 12345;
    shown.energy = 2;
    shown.letters = 0x1f;
    systems::SceneLayers layers;
    systems::LayerImages images;
    systems::add_status(*video, data, shown, layers);

    // The values the face composes its words from.
    CHECK(layers.status.size() == std::size_t{320} * 23);
    CHECK(layers.status_values.lives == 9);
    CHECK(layers.status_values.score == 12345);
    CHECK(layers.status_values.energy == 2);
    CHECK(layers.status_values.letters == 0x1f);

    // And the page's own bar, glyphs and all: the face writes over the places it composes and keeps the rest as pictures.
    constexpr std::size_t kStride = 320;
    const std::uint8_t backdrop = layers.status[1 * kStride];  // the panel's flat row, one in from its top
    CHECK(layers.status[2 * kStride + 30] != backdrop);  // "LIVES:"'s ink, from the panel
    CHECK(layers.status[9 * kStride + 45] != backdrop);  // the lives' own cell
}

namespace {

// A recipe's ranges are in the backdrop and its tones have a length.
void check_recipe(const systems::FillRecipe& r) {
    CAPTURE(r.name);
    const auto rule = [](const systems::EdgeRule& e, int size) {
        if (e.fill != systems::EdgeFill::Band && e.fill != systems::EdgeFill::Repeat) return;
        CHECK(e.from >= 0);
        CHECK(e.from <= e.to);
        CHECK(e.to < size);
    };
    CHECK(r.rows > 0);
    CHECK(r.rows <= systems::kBackdropRows);
    rule(r.above, r.rows);
    rule(r.below, r.rows);
    rule(r.left, core::IndexedFrame::kWidth);
    rule(r.right, core::IndexedFrame::kWidth);
    for (const systems::EdgeTone& t : {r.tone_above, r.tone_below, r.tone_left, r.tone_right}) {
        if (t.tone == systems::FillTone::FadeTo) CHECK(t.length > 0);
        if (t.tone == systems::FillTone::Darken) CHECK((t.percent >= 0 && t.percent <= 100));
    }
}

}  // namespace

TEST_CASE("every backdrop a level uses has a recipe, and every recipe is in range") {
    auto opened = core::GameFiles::open(game_dir());
    REQUIRE(std::holds_alternative<core::GameFiles>(opened));
    const auto& files = std::get<core::GameFiles>(opened);
    const systems::FillTables& t = systems::fill_tables();
    for (int index = 0; systems::Level::exists(index); ++index) {
        auto video = std::make_unique<core::Video>();
        const systems::Level level = systems::Level::load(files, index, *video);
        const int backdrop = systems::backdrop_number(level.data());
        CAPTURE(index);
        CAPTURE(backdrop);
        CHECK(t.by_backdrop.count(backdrop) == 1);
    }
    for (const auto& [backdrop, recipe] : t.by_backdrop) check_recipe(*recipe);
    for (const systems::FillPlace& place : t.places) {
        CHECK(place.left < place.right);
        CHECK(place.top < place.bottom);
        check_recipe(*place.recipe);
    }
    for (const systems::FillRecipe* recipe : t.named) check_recipe(*recipe);
}

int main(int argc, char** argv) {
    if (game_dir() == nullptr || !std::filesystem::exists(std::filesystem::path(game_dir()) / "PRE2.SQZ")) return 77;
    return doctest::Context(argc, argv).run();
}

TEST_CASE("every chunk a picture touches has all its tiles from the map, and the tiles round it, whichever column the view is at") {
    auto opened = core::GameFiles::open(game_dir());
    REQUIRE(std::holds_alternative<core::GameFiles>(opened));
    const auto& files = std::get<core::GameFiles>(opened);
    auto video = std::make_unique<core::Video>();
    systems::Level level = systems::Level::load(files, 0, *video);
    const auto map = [&](int col, int row) { return level.map_at(static_cast<std::uint16_t>(row), static_cast<std::uint16_t>(col)); };
    constexpr int kColumns = 256, kRows = 49, kChunk = systems::kChunkTiles;
    const auto chunk_start = [](int tile) { return tile / kChunk * kChunk; };
    for (const std::pair<int, int> area : {std::pair<int, int>{341, 176}, {320, 176}}) {  // widescreen, and the game's own view
        std::set<std::pair<int, int>> beside;  // the tiles left of the picture's span, as the view moves a column at a time
        for (int view_col = 40; view_col < 40 + kChunk; ++view_col) {
            systems::SceneLayers layers;
            systems::LayerImages images;
            layers.view_x = view_col * 16;
            layers.view_y = 20 * 16;
            systems::widen(*video, level.data(), map, {area.first, area.second, kColumns, kRows, systems::black_colours(level.palette())}, layers, images);
            const int left = (layers.view_x + layers.pan_x) >> 4, right = (layers.view_x + layers.pan_x + layers.wide - 1) >> 4;
            const int top = (layers.view_y + layers.pan_y) >> 4, bottom = (layers.view_y + layers.pan_y + layers.tall - 1) >> 4;
            int missing = 0;
            for (int row = chunk_start(top) - 1; row <= chunk_start(bottom) + kChunk; ++row) {
                for (int col = chunk_start(left) - 1; col <= chunk_start(right) + kChunk; ++col) missing += layers.tiles.count({col, row}) == 0 ? 1 : 0;
            }
            CHECK(missing == 0);
            // The chunk at the left edge is the same tiles at each of the four views: the map's.
            for (int row = top; row <= bottom; ++row) {
                const int col = chunk_start(left);
                REQUIRE(layers.tiles.count({col, row}) == 1);
                CHECK(layers.tiles.at({col, row})->tile == map(col, row));
                beside.insert({col, row});
            }
        }
        CHECK(beside.size() <= static_cast<std::size_t>(2 * 12));  // one chunk column, or two as the view crosses into the next
    }
}

TEST_CASE("the map's image at its screen_left is the screen's own pixels across the 312 shown, the whole pan through") {
    auto opened = core::GameFiles::open(game_dir());
    REQUIRE(std::holds_alternative<core::GameFiles>(opened));
    const auto& files = std::get<core::GameFiles>(opened);
    auto video = std::make_unique<core::Video>();
    systems::Level level = systems::Level::load(files, 1, *video);
    core::State s{};
    systems::MapScreen map(s, level.data(), files.unpacked("MAP"), *video, 1);
    const std::vector<std::uint8_t> image = map.image_rows();
    constexpr int kImage = systems::MapScreen::kImagePixels;
    int pages = 0;
    int differ = 0;
    int past_shown = 0;
    while (map.step()) {
        ++pages;
        const core::IndexedFrame page = map.page();
        for (int y = 0; y < 200; ++y) {
            for (int x = 0; x < 320; ++x) {
                const std::uint8_t mine = page.pixels[static_cast<std::size_t>(y) * 320 + x];
                if (x >= systems::MapScreen::kShownWidth) {
                    past_shown += mine != 0;
                    continue;
                }
                const int at = map.screen_left() + x;
                const std::uint8_t theirs = at >= 0 && at < kImage ? image[static_cast<std::size_t>(y) * kImage + static_cast<std::size_t>(at)] : 0;
                differ += mine != theirs;
            }
        }
    }
    CHECK(pages > 600);
    CHECK(differ == 0);
    CHECK(past_shown == 0);
}

TEST_CASE("the choice screen is the file's tile at its pattern place, repeating every 320 by 199, across the 312 shown") {
    auto opened = core::GameFiles::open(game_dir());
    REQUIRE(std::holds_alternative<core::GameFiles>(opened));
    const auto& files = std::get<core::GameFiles>(opened);
    auto video = std::make_unique<core::Video>();
    systems::Level level = systems::Level::load(files, 0, *video);
    core::State s{};
    systems::MotifScreen motif(files, s, *video, [](int) { return std::uint16_t{0}; }, false);
    constexpr int kShown = systems::MotifScreen::kShownWidth;
    int passes = 0;
    int moved_down = 0;
    int differ = 0;
    int edge_rows = 0;
    int past_shown = 0;
    int tall_differ = 0;
    std::pair<int, int> was{0, 0};
    for (int pass = 0; pass < 600 && motif.step(); ++pass) {
        const std::vector<std::uint8_t>& screen = motif.picture();
        const std::vector<std::uint8_t> mine = motif.wide_page(320, 200, 0, 0);
        for (int y = 0; y < 200; ++y) {
            for (int x = 0; x < 320; ++x) {
                const std::size_t i = static_cast<std::size_t>(y) * 320 + static_cast<std::size_t>(x);
                if (x >= kShown) {
                    past_shown += screen[i] != 0;
                    continue;
                }
                if (screen[i] == mine[i]) continue;
                if (y == 0 || y == 199) ++edge_rows;
                else ++differ;
            }
        }
        // As tall as a 4:3 area: the 200 in the middle, and the pattern going on 20 rows above and below, as the 200 shows it moved
        // 20 down or up (its top and bottom 20 rows have no text).
        const std::vector<std::uint8_t> tall = motif.wide_page(320, 240, 0, 0);
        const std::vector<std::uint8_t> up = motif.wide_page(320, 200, 0, -20);
        const std::vector<std::uint8_t> down = motif.wide_page(320, 200, 0, 20);
        for (int y = 0; y < 240; ++y) {
            const std::vector<std::uint8_t>& rows = y < 20 ? up : y >= 220 ? down : mine;
            const int from = y < 20 ? y : y >= 220 ? y - 40 : y - 20;
            tall_differ += !std::equal(tall.begin() + y * 320, tall.begin() + (y + 1) * 320, rows.begin() + from * 320);
        }
        moved_down += motif.pattern_place().second != was.second;
        was = motif.pattern_place();
        ++passes;
    }
    CHECK(passes == 600);
    CHECK(moved_down > 100);
    CHECK(differ == 0);
    CHECK(past_shown == 0);
    CHECK(tall_differ == 0);
    MESSAGE("rows 0 and 199 differ in " << edge_rows << " pixels over the passes: the rows being copied round");
}
