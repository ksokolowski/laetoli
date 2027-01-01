// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
// The effects' words and scores read from the player's files, on every level. Exits 77 without them.
#define DOCTEST_CONFIG_IMPLEMENT
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "core/game_files.hpp"
#include "doctest.h"
#include "presentation/banner_text.hpp"
#include "presentation/layered.hpp"
#include "systems/level.hpp"
#include "systems/scene_layers.hpp"

namespace {

const char* game_dir() { return std::getenv("LAETOLI_GAME_DATA"); }

struct Said {
    std::uint16_t frame;
    const char* says;
};

const std::vector<Said> kSaid = {
    {0x4a, "100"},    {0x4b, "200"},    {0x4c, "300"},     {0x4d, "500"},  {0x4e, "600"},    {0x4f, "700"},    {0x50, "750"},
    {0x51, "800"},    {0x52, "1000"},   {0x53, "2000"},    {0x54, "5000"}, {0x55, "8000"},   {0x56, "10.000"}, {0x57, "20.000"},
    {0x58, "30.000"}, {0x59, "60.000"}, {0x5a, "100.000"}, {0xe0, "X2"},   {0xe1, "X3"},     {0x12d, "X4"},    {0x12e, "X6"},
    {0x12f, "X8"},    {0xe3, "UP"},     {0xe4, "YUCK!!"},  {0xe5, "EXTRA!"}, {0xe6, "SUPER!"}, {0xe7, "YEAH!"},
};

std::string middles(const presentation::BannerLayout& layout) {
    std::string out;
    for (const presentation::BannerGlyph& g : layout.glyphs) out += std::to_string(g.middle_colour) + " ";
    return out;
}

}  // namespace

int main(int argc, char** argv) {
    if (game_dir() == nullptr || !std::filesystem::exists(std::filesystem::path(game_dir()) / "PRE2.SQZ")) return 77;
    return doctest::Context(argc, argv).run();
}

TEST_CASE("every word and score splits into as many characters as it says, on every level, and the heart is no word") {
    auto opened = core::GameFiles::open(game_dir());
    REQUIRE(std::holds_alternative<core::GameFiles>(opened));
    const auto& files = std::get<core::GameFiles>(opened);
    for (int index = 0; index < 16; ++index) {
        auto video = std::make_unique<core::Video>();
        const systems::Level level = systems::Level::load(files, index, *video);
        systems::LayerImages images;
        for (const Said& s : kSaid) {
            CAPTURE(index);
            CAPTURE(s.says);
            const std::optional<presentation::BannerLayout> layout = presentation::banner_layout(s.frame, images.sprite(*video, level.data(), s.frame, false, 0));
            REQUIRE(layout.has_value());
            REQUIRE(layout->glyphs.size() == std::string(s.says).size());
            for (std::size_t i = 0; i < layout->glyphs.size(); ++i) CHECK(layout->glyphs[i].says == s.says[i]);
        }
        CHECK_FALSE(presentation::banner_layout(0xe2, images.sprite(*video, level.data(), 0xe2, false, 0)).has_value());
    }
}

TEST_CASE("the characters' colours are the sprites' indices: YUCK!! alternates, the ! has its own, 100.000 is ringed, 1UP keeps its face") {
    auto opened = core::GameFiles::open(game_dir());
    REQUIRE(std::holds_alternative<core::GameFiles>(opened));
    const auto& files = std::get<core::GameFiles>(opened);
    auto video = std::make_unique<core::Video>();
    const systems::Level level = systems::Level::load(files, 0, *video);
    systems::LayerImages images;
    const auto layout = [&](std::uint16_t frame) { return *presentation::banner_layout(frame, images.sprite(*video, level.data(), frame, false, 0)); };
    CHECK(middles(layout(0xe4)) == "5 7 5 7 5 7 ");
    CHECK(middles(layout(0xe5)) == "10 10 10 10 10 7 ");
    CHECK(middles(layout(0xe6)) == "7 7 7 7 7 15 ");
    CHECK(middles(layout(0xe7)) == "15 15 15 15 7 ");
    CHECK(layout(0xe4).glyphs[0].bottom_colour == 3);
    CHECK(layout(0x5a).ring == 5);
    CHECK(layout(0x4a).ring < 0);
    const presentation::BannerLayout life = layout(0xe3);
    CHECK(middles(life) == "7 7 ");
    CHECK(life.keep_to > 0);
    CHECK(life.keep_to < life.glyphs[0].left);
}

TEST_CASE("only the effect slots' sprites are banners") {
    CHECK(presentation::in_effect_slot(0x5450));
    CHECK(presentation::in_effect_slot(0x5450 + 15 * 0x12));
    CHECK_FALSE(presentation::in_effect_slot(0x5450 + 16 * 0x12));
    CHECK_FALSE(presentation::in_effect_slot(0x5451));
    CHECK_FALSE(presentation::in_effect_slot(0x50a8));
    CHECK_FALSE(presentation::in_effect_slot(0xffff));
}

TEST_CASE("a banner made ahead is the one its first picture uses, the same pixels, and is made once") {
    auto opened = core::GameFiles::open(game_dir());
    REQUIRE(std::holds_alternative<core::GameFiles>(opened));
    const auto& files = std::get<core::GameFiles>(opened);
    auto video = std::make_unique<core::Video>();
    const systems::Level level = systems::Level::load(files, 0, *video);
    systems::LayerImages images;
    presentation::HdText face;
    REQUIRE(face.load(presentation::find_font("", "Goldman-Bold.ttf")));
    const presentation::StatusHud hud{&face, 2};
    presentation::PictureStyle style;
    style.enhanced = true;
    style.profile = "xbrf";
    style.scale = 2;
    const std::vector<std::uint8_t>& palette = level.palette();
    for (const std::uint16_t frame : presentation::banner_frames()) {
        CAPTURE(frame);
        const systems::LayerImage& image = images.sprite(*video, level.data(), frame, false, 0);
        systems::LayerSprite sprite;
        sprite.frame = frame;
        sprite.slot = 0x5450;
        sprite.image = &image;
        presentation::LayeredPicture cold;
        cold.element_in(image, palette, style);  // the colours and style kept, as a picture before it would
        const presentation::Picture made_cold = cold.sprite_element(sprite, palette, style, hud);
        presentation::LayeredPicture warm;
        CHECK_FALSE(warm.warm_banner(image, frame, palette, style, hud));  // nothing kept yet: not its colours
        warm.element_in(image, palette, style);
        const std::size_t before = warm.kept().made[1];
        CHECK(warm.warm_banner(image, frame, palette, style, hud));
        CHECK_FALSE(warm.warm_banner(image, frame, palette, style, hud));
        const presentation::Picture& made_warm = warm.sprite_element(sprite, palette, style, hud);
        CHECK(warm.kept().made[1] == before + 1);
        CHECK(made_warm.width == made_cold.width);
        CHECK(made_warm.rgba == made_cold.rgba);
    }
}
