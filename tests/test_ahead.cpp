// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
// Chunks made ahead of the camera, from the player's files: they're the ones the next picture uses, and it's the picture made without
// them. Exits 77 without the files.
#define DOCTEST_CONFIG_IMPLEMENT
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <string>
#include <utility>
#include <variant>

#include "core/game_files.hpp"
#include "core/planar.hpp"
#include "doctest.h"
#include "presentation/layered.hpp"
#include "systems/camera.hpp"
#include "systems/level.hpp"
#include "systems/scene_layers.hpp"

namespace {

const char* game_dir() { return std::getenv("LAETOLI_GAME_DATA"); }

constexpr int kColumns = 256;
constexpr int kChunkWorld = systems::kChunkTiles * systems::kTilePixels;

presentation::PictureStyle style_of(const char* profile) {
    presentation::PictureStyle style;
    style.enhanced = true;
    style.profile = profile;
    style.scale = 2;
    return style;
}

struct Scene {
    const core::Video& video;
    const systems::Level& level;
    systems::PictureArea area;
};

systems::SceneLayers view_at(const Scene& scene, int x, int y, systems::LayerImages& images) {
    const auto map = [&](int col, int row) { return scene.level.map_at(static_cast<std::uint16_t>(row), static_cast<std::uint16_t>(col)); };
    systems::SceneLayers layers;
    layers.view_x = x;
    layers.view_y = y;
    systems::widen(scene.video, scene.level.data(), map, scene.area, layers, images);
    return layers;
}

// A picture at (x, y), the ring round it made ahead, then the picture a chunk on, `toward`: nothing left to make, and the picture a
// cold one makes there. How many chunks made ahead it showed: none where the chunks it moved onto show what others did already, as
// the sky does.
std::size_t moves_onto_made(const Scene& scene, int x, int y, std::pair<int, int> toward, const presentation::PictureStyle& style) {
    CAPTURE(x);
    CAPTURE(y);
    CAPTURE(toward.first);
    CAPTURE(toward.second);
    const auto map = [&](int col, int row) { return scene.level.map_at(static_cast<std::uint16_t>(row), static_cast<std::uint16_t>(col)); };
    const core::IndexedFrame page{};
    const std::vector<std::uint8_t>& palette = scene.level.palette();
    systems::LayerImages images;
    presentation::LayeredPicture warm;
    warm.compose(view_at(scene, x, y, images), page, palette, style);
    systems::SceneLayers ahead = view_at(scene, x, y, images);
    systems::reach_ahead(scene.video, scene.level.data(), map, scene.area, 1, ahead, images);
    int calls = 0;
    while (warm.prepare_ahead(ahead.tiles, 1, toward, 4) > 0) REQUIRE(++calls < 100);
    const presentation::LayeredPicture::Kept before = warm.kept();
    CHECK(before.made_ahead > 0);
    CHECK(before.shown_ahead == 0);
    const systems::SceneLayers moved = view_at(scene, x + toward.first * kChunkWorld, y + toward.second * kChunkWorld, images);
    const presentation::Picture& warm_moved = warm.compose(moved, page, palette, style);
    CHECK(warm.kept().made[0] == before.made[0]);  // nothing the move shows was left to make
    presentation::LayeredPicture cold;
    const presentation::Picture& cold_moved = cold.compose(moved, page, palette, style);
    CHECK(warm_moved.width == cold_moved.width);
    CHECK(warm_moved.height == cold_moved.height);
    CHECK(warm_moved.rgba == cold_moved.rgba);
    return warm.kept().shown_ahead;
}

}  // namespace

int main(int argc, char** argv) {
    if (game_dir() == nullptr || !std::filesystem::exists(std::filesystem::path(game_dir()) / "PRE2.SQZ")) return 77;
    return doctest::Context(argc, argv).run();
}

TEST_CASE("chunks made ahead are the ones a picture a chunk on uses, and it's the picture made without them, each way, on four levels") {
    auto opened = core::GameFiles::open(game_dir());
    REQUIRE(std::holds_alternative<core::GameFiles>(opened));
    const auto& files = std::get<core::GameFiles>(opened);
    std::size_t shown = 0;
    for (const int index : {0, 3, 7, 12}) {
        CAPTURE(index);
        auto video = std::make_unique<core::Video>();
        const systems::Level level = systems::Level::load(files, index, *video);
        const int rows = systems::rows_in_reach(level.data());
        const Scene scene{*video, level, {341, 176, kColumns, rows, systems::black_colours(level.palette())}};
        const int y = std::max(rows / 2 - 6, 4) * systems::kTilePixels;
        for (const std::pair<int, int> toward : {std::pair<int, int>{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) shown += moves_onto_made(scene, 60 * systems::kTilePixels + 8, y, toward, style_of("retro"));
    }
    CHECK(shown >= 16);  // most moves show some
}

TEST_CASE("with xBRF, the chunks made ahead are the scaler's, the same pixels as made when shown") {
    auto opened = core::GameFiles::open(game_dir());
    REQUIRE(std::holds_alternative<core::GameFiles>(opened));
    const auto& files = std::get<core::GameFiles>(opened);
    auto video = std::make_unique<core::Video>();
    const systems::Level level = systems::Level::load(files, 0, *video);
    const Scene scene{*video, level, {341, 176, kColumns, systems::rows_in_reach(level.data()), systems::black_colours(level.palette())}};
    CHECK(moves_onto_made(scene, 40 * systems::kTilePixels, 20 * systems::kTilePixels, {1, 0}, style_of("xbrf")) > 0);
}

TEST_CASE("a sprite frame made ahead is the one a picture then uses, the same pixels, and is made once") {
    auto opened = core::GameFiles::open(game_dir());
    REQUIRE(std::holds_alternative<core::GameFiles>(opened));
    const auto& files = std::get<core::GameFiles>(opened);
    auto video = std::make_unique<core::Video>();
    const systems::Level level = systems::Level::load(files, 0, *video);
    CHECK(systems::sprite_has_picture(*video, level.data(), 9));  // the hero, standing
    CHECK_FALSE(systems::sprite_has_picture(*video, level.data(), static_cast<std::uint16_t>(video->sprite_at.size())));
    const Scene scene{*video, level, {341, 176, kColumns, systems::rows_in_reach(level.data()), systems::black_colours(level.palette())}};
    const presentation::PictureStyle style = style_of("xbrf");
    const std::vector<std::uint8_t>& palette = level.palette();
    systems::LayerImages images;
    for (const std::uint16_t frame : {std::uint16_t{9}, std::uint16_t{10}, std::uint16_t{0x40}}) {
        CAPTURE(frame);
        if (!systems::sprite_has_picture(*video, level.data(), frame)) continue;
        for (const bool flipped : {false, true}) {
            const systems::LayerImage& image = images.sprite(*video, level.data(), frame, flipped, 0);
            presentation::LayeredPicture warm;
            CHECK_FALSE(warm.prepare_sprite_ahead(image));  // nothing kept yet: no colours to make it in
            warm.compose(view_at(scene, 40 * systems::kTilePixels, 20 * systems::kTilePixels, images), core::IndexedFrame{}, palette, style);
            const std::size_t before = warm.kept().made[1];
            CHECK(warm.prepare_sprite_ahead(image));
            CHECK_FALSE(warm.prepare_sprite_ahead(image));
            CHECK(warm.kept().made[1] == before + 1);
            const presentation::Picture& made_ahead = warm.element(image, palette, style);
            CHECK(warm.kept().made[1] == before + 1);
            CHECK(warm.kept().sprites_shown_ahead == 1);
            presentation::LayeredPicture cold;
            const presentation::Picture& made_cold = cold.element(image, palette, style);
            CHECK(made_ahead.width == made_cold.width);
            CHECK(made_ahead.rgba == made_cold.rgba);
        }
    }
}
