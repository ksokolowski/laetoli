// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include <doctest.h>

#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

#include "presentation/backdrop_tone.hpp"
#include "presentation/layered.hpp"
#include "presentation/layered_draw.hpp"
#include "systems/backdrop_fill.hpp"

namespace {

// Colour 0 grey, colour 1 black, the rest black too.
std::vector<std::uint8_t> palette() {
    std::vector<std::uint8_t> out(16 * 3, 0);
    out[0] = out[1] = out[2] = 40;
    return out;
}

// A picture `width` by `height`, all colour 0.
std::vector<std::uint8_t> plain_picture(int width, int height) {
    const presentation::Rgba c = presentation::colour_of(0, palette());
    std::vector<std::uint8_t> rgba;
    for (int i = 0; i < width * height; ++i) rgba.insert(rgba.end(), c.begin(), c.end());
    return rgba;
}

int red_at(const std::vector<std::uint8_t>& rgba, int width, int x, int y) { return rgba[static_cast<std::size_t>((y * width + x) * 4)]; }
int alpha_at(const std::vector<std::uint8_t>& rgba, int width, int x, int y) { return rgba[static_cast<std::size_t>((y * width + x) * 4 + 3)]; }

const int plain = presentation::colour_of(0, palette())[0];

int scaled(int value, double by) { return static_cast<int>(std::lround(value * by)); }

}  // namespace

TEST_CASE("backdrop tone: a fade reaches its colour at its length") {
    std::vector<std::uint8_t> rgba = plain_picture(4, 6);
    systems::FillRecipe recipe;
    recipe.tone_above = {systems::FillTone::FadeTo, 1, 4, 0};
    presentation::tone_backdrop(rgba, 4, 6, 0, 4, recipe, palette());  // rows 0 to 3 made up above
    CHECK(red_at(rgba, 4, 0, 3) == scaled(plain, 3 / 4.0));  // d = 0: a quarter of the way
    CHECK(red_at(rgba, 4, 0, 2) == scaled(plain, 2 / 4.0));
    CHECK(red_at(rgba, 4, 3, 0) == 0);                       // d = 3: there
    CHECK(red_at(rgba, 4, 0, 4) == plain);                   // the backdrop itself
    CHECK(alpha_at(rgba, 4, 0, 0) == 255);
}

TEST_CASE("backdrop tone: darkening is by percent, on every side") {
    systems::FillRecipe recipe;
    recipe.tone_left = {systems::FillTone::Darken, 0, 0, 25};
    recipe.tone_right = {systems::FillTone::Darken, 0, 0, 50};
    recipe.tone_below = {systems::FillTone::Darken, 0, 0, 10};
    std::vector<std::uint8_t> rgba = plain_picture(4, 4);
    presentation::tone_backdrop(rgba, 4, 4, 2, 0, recipe, palette());  // columns 0 and 1 made up on the left
    CHECK(red_at(rgba, 4, 0, 0) == scaled(plain, 0.75));
    CHECK(red_at(rgba, 4, 1, 3) == scaled(plain, 0.75));
    CHECK(red_at(rgba, 4, 2, 0) == plain);
    rgba = plain_picture(4, 4);
    presentation::tone_backdrop(rgba, 4, 4, -318, -198, recipe, palette());  // columns 2 and 3 past the right, rows 2 and 3 below
    CHECK(red_at(rgba, 4, 1, 1) == plain);
    CHECK(red_at(rgba, 4, 2, 0) == scaled(plain, 0.5));
    CHECK(red_at(rgba, 4, 0, 2) == scaled(plain, 0.9));
    CHECK(red_at(rgba, 4, 3, 3) == scaled(scaled(plain, 0.9), 0.5));  // a corner: below, then right
}

TEST_CASE("backdrop tone: below a backdrop ended early, the tone starts past its last row") {
    systems::FillRecipe recipe;
    recipe.rows = 176;
    recipe.tone_below = {systems::FillTone::Darken, 0, 0, 10};
    std::vector<std::uint8_t> rgba = plain_picture(4, 4);
    presentation::tone_backdrop(rgba, 4, 4, 0, -174, recipe, palette());  // rows 174 to 177
    CHECK(red_at(rgba, 4, 0, 1) == plain);
    CHECK(red_at(rgba, 4, 0, 2) == scaled(plain, 0.9));
}

TEST_CASE("backdrop tone: a recipe with no tones leaves the picture as it was") {
    std::vector<std::uint8_t> rgba = plain_picture(4, 4);
    const std::vector<std::uint8_t> was = rgba;
    presentation::tone_backdrop(rgba, 4, 4, 2, 2, systems::mirror_recipe(), palette());
    CHECK(rgba == was);
}

TEST_CASE("backdrop tone: the backdrop is made again when its recipe changes, and kept when it doesn't") {
    systems::SceneLayers layers;
    layers.status.assign(std::size_t{320} * 23, 0);
    layers.backdrop = std::make_shared<const std::vector<std::uint8_t>>(std::size_t{320} * systems::kBackdropRows, 0);
    layers.fill = &systems::mirror_recipe();
    presentation::PictureStyle style;
    style.enhanced = true;
    style.profile = "retro";
    style.scale = 2;
    const core::IndexedFrame page{};
    presentation::LayeredPicture picture;
    picture.compose(layers, page, palette(), style);
    CHECK(picture.kept().made[3] == 1);
    picture.compose(layers, page, palette(), style);
    CHECK(picture.kept().made[3] == 1);
    layers.fill = &systems::open_sky_recipe();
    picture.compose(layers, page, palette(), style);
    CHECK(picture.kept().made[3] == 2);
}
