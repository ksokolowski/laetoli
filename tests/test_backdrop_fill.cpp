// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include <cstdint>
#include <functional>
#include <string>
#include <vector>
#include "doctest.h"
#include "systems/backdrop_fill.hpp"

namespace {

constexpr int kWide = 320;
constexpr int kRows = 200;

std::vector<std::uint8_t> backdrop_of(const std::function<int(int, int)>& pixel) {
    std::vector<std::uint8_t> out(static_cast<std::size_t>(kWide) * kRows);
    for (int y = 0; y < kRows; ++y) {
        for (int x = 0; x < kWide; ++x) out[static_cast<std::size_t>(y * kWide + x)] = static_cast<std::uint8_t>(pixel(x, y) % 256);
    }
    return out;
}

int grid_at(int x, int y) { return (x + 7 * y) % 256; }

const std::vector<std::uint8_t> rows = backdrop_of([](int, int y) { return y; });
const std::vector<std::uint8_t> cols = backdrop_of([](int x, int) { return x; });
const std::vector<std::uint8_t> grid = backdrop_of(grid_at);

}  // namespace

TEST_CASE("the backdrop past the view is mirrored, and mirrored again however wide the picture") {
    CHECK(systems::mirror(0, kWide) == 0);
    CHECK(systems::mirror(319, kWide) == 319);
    CHECK(systems::mirror(320, kWide) == 319);  // the edge, then back across
    CHECK(systems::mirror(-1, kWide) == 0);
    CHECK(systems::mirror(639, kWide) == 0);
    CHECK(systems::mirror(640, kWide) == 0);  // a 768 picture with all its spare on one side reaches past here
    CHECK(systems::mirror(700, kWide) == 60);
    CHECK(systems::mirror(-701, kWide) == 60);  // the same both ways
    CHECK(systems::mirror(-321, kWide) == 319);
}

TEST_CASE("above a backdrop whose top row is one colour the sky goes on; any other is mirrored") {
    std::vector<std::uint8_t> sky(static_cast<std::size_t>(kWide) * kRows, 4);
    sky[static_cast<std::size_t>(kWide) * 60] = 12;  // a mountain lower down
    CHECK(systems::open_sky(sky));
    const systems::FillRecipe& open = systems::open_sky_recipe();
    CHECK(systems::filled_index(rows, open, 5, -1) == 0);
    CHECK(systems::filled_index(rows, open, 5, -168) == 0);
    CHECK(systems::filled_index(rows, open, 5, 5) == 5);
    CHECK(systems::filled_index(rows, open, 5, 200) == 199);  // below, mirrored as before

    std::vector<std::uint8_t> forest = sky;
    forest[319] = 9;  // a branch in the top row
    CHECK_FALSE(systems::open_sky(forest));
    const systems::FillRecipe& mirrored = systems::mirror_recipe();
    CHECK(systems::filled_index(rows, mirrored, 5, -1) == 0);
    CHECK(systems::filled_index(rows, mirrored, 5, -61) == 60);
    CHECK(systems::filled_index(cols, mirrored, 320, 5) == 319 % 256);
    CHECK(systems::filled_index(cols, mirrored, -701, 5) == 60);
}

TEST_CASE("a band above goes up from its first row and back, below from its last") {
    systems::FillRecipe r;
    r.above = {systems::EdgeFill::Band, 10, 19};
    r.below = {systems::EdgeFill::Band, 180, 189};
    CHECK(systems::filled_index(rows, r, 5, -1) == 10);
    CHECK(systems::filled_index(rows, r, 5, -10) == 19);
    CHECK(systems::filled_index(rows, r, 5, -11) == 19);
    CHECK(systems::filled_index(rows, r, 5, -21) == 10);
    CHECK(systems::filled_index(rows, r, 5, 200) == 189);
    CHECK(systems::filled_index(rows, r, 5, 210) == 180);
}

TEST_CASE("a repeat above tiles its band upward from its last row, below downward from its first") {
    systems::FillRecipe r;
    r.above = {systems::EdgeFill::Repeat, 10, 19};
    r.below = {systems::EdgeFill::Repeat, 180, 189};
    CHECK(systems::filled_index(rows, r, 5, -1) == 19);
    CHECK(systems::filled_index(rows, r, 5, -10) == 10);
    CHECK(systems::filled_index(rows, r, 5, -11) == 19);
    CHECK(systems::filled_index(rows, r, 5, 200) == 180);
    CHECK(systems::filled_index(rows, r, 5, 210) == 180);
}

TEST_CASE("bands and repeats work on the sides as on rows") {
    systems::FillRecipe r;
    r.left = {systems::EdgeFill::Band, 0, 9};
    r.right = {systems::EdgeFill::Repeat, 300, 309};
    CHECK(systems::filled_index(cols, r, -1, 5) == 0);
    CHECK(systems::filled_index(cols, r, -10, 5) == 9);
    CHECK(systems::filled_index(cols, r, 320, 5) == 300 % 256);
    CHECK(systems::filled_index(cols, r, 330, 5) == 300 % 256);
    CHECK(systems::filled_index(cols, r, 329, 5) == 309 % 256);
}

TEST_CASE("carry and colour, and a corner takes its row from above and its column from the side") {
    systems::FillRecipe r;
    r.above = {systems::EdgeFill::Carry};
    r.right = {systems::EdgeFill::Carry};
    CHECK(systems::filled_index(rows, r, 7, -50) == 0);  // row 0
    CHECK(systems::filled_index(cols, r, 400, 3) == 319 % 256);  // column 319
    CHECK(systems::filled_index(grid, r, 400, -50) == grid_at(319, 0));  // the corner: row 0, column 319
    r.left = {systems::EdgeFill::Colour, 0, 0, 9};
    CHECK(systems::filled_index(rows, r, -1, 50) == 9);
    r.above = {systems::EdgeFill::Colour, 0, 0, 3};
    CHECK(systems::filled_index(rows, r, -1, -1) == 3);  // the vertical colour first
}

TEST_CASE("inside the backdrop every recipe is the backdrop") {
    for (const systems::EdgeFill fill : {systems::EdgeFill::Mirror, systems::EdgeFill::Carry, systems::EdgeFill::Band, systems::EdgeFill::Repeat, systems::EdgeFill::Colour}) {
        systems::FillRecipe r;
        r.above = r.below = r.left = r.right = {fill, 0, 9, 77};
        for (const auto& [x, y] : {std::pair{0, 0}, std::pair{319, 199}, std::pair{160, 100}}) CHECK(systems::filled_index(grid, r, x, y) == grid_at(x, y));
    }
}

namespace {

const systems::FillRecipe recipe_a{"a", kRows, {}, {}, {}, {}, {}, {}, {}, {}};
const systems::FillRecipe recipe_b{"b", kRows, {}, {}, {}, {}, {}, {}, {}, {}};
const systems::FillRecipe recipe_c{"trial", kRows, {}, {}, {}, {}, {}, {}, {}, {}};

systems::FillTables tables() {
    systems::FillTables t;
    t.by_backdrop[2] = &recipe_a;
    t.places.push_back({4, 0, 0, 100, 100, &recipe_b});
    t.named.push_back(&recipe_c);
    return t;
}

}  // namespace

TEST_CASE("a place wins over its backdrop's recipe, and the setting over both") {
    const systems::FillTables t = tables();
    const std::vector<std::uint8_t>& sky = rows;   // its top row one colour
    const std::vector<std::uint8_t>& forest = cols;
    CHECK(&systems::recipe_for(t, "recipes", 2, -1, sky) == &recipe_a);
    CHECK(&systems::recipe_for(t, "recipes", 2, 0, sky) == &recipe_b);
    CHECK(&systems::recipe_for(t, "mirror", 2, 0, sky) == &systems::mirror_recipe());
    CHECK(&systems::recipe_for(t, "trial", 2, 0, sky) == &recipe_c);
    CHECK(&systems::recipe_for(t, "no-such", 2, -1, sky) == &recipe_a);  // a name no recipe has is the table's choice
    CHECK(&systems::recipe_for(t, "recipes", 9, -1, sky) == &systems::open_sky_recipe());  // a backdrop the table hasn't
    CHECK(&systems::recipe_for(t, "recipes", 9, -1, forest) == &systems::mirror_recipe());
}

TEST_CASE("a place is left only past its margin") {
    const systems::FillTables t = tables();
    CHECK(systems::place_for(t, 4, 50, 50, -1) == 0);
    CHECK(systems::place_for(t, 4, 110, 50, -1) == -1);
    CHECK(systems::place_for(t, 4, 110, 50, 0) == 0);  // inside the margin: kept
    CHECK(systems::place_for(t, 4, 100 + systems::kPlaceMargin, 50, 0) == -1);
    CHECK(systems::place_for(t, 4, 50, -1 - systems::kPlaceMargin, 0) == -1);
    CHECK(systems::place_for(t, 5, 50, 50, -1) == -1);  // another level
}

TEST_CASE("the forest's backdrop is mirrored and darkened above and below, and only mirrored at the sides") {
    const std::string setting = "recipes";
    const systems::FillRecipe& f = systems::recipe_for(systems::fill_tables(), setting, 1, -1, cols);
    CHECK(std::string(f.name) == "forest");
    CHECK(f.above.fill == systems::EdgeFill::Mirror);
    CHECK(f.tone_above.tone == systems::FillTone::Darken);
    CHECK(f.tone_above.percent == 40);
    CHECK(f.rows == 176);  // its rows below the game's view are black: the bar covers them
    CHECK(f.tone_below.tone == systems::FillTone::Darken);
    CHECK(f.tone_below.percent == 40);
    for (const systems::EdgeRule& e : {f.below, f.left, f.right}) CHECK(e.fill == systems::EdgeFill::Mirror);
    for (const systems::EdgeTone& t : {f.tone_left, f.tone_right}) CHECK(t.tone == systems::FillTone::None);
}

TEST_CASE("backdrop 4's sky is carried up, its rows past the game's view are left out, and below it's darkened") {
    const std::string setting = "recipes";
    const systems::FillRecipe& f = systems::recipe_for(systems::fill_tables(), setting, 4, -1, rows);
    CHECK(std::string(f.name) == "feast");
    CHECK(f.above.fill == systems::EdgeFill::Carry);
    CHECK(f.rows == 176);  // its rows from 176 are one colour, under the game's bar
    for (const systems::EdgeRule& e : {f.below, f.left, f.right}) CHECK(e.fill == systems::EdgeFill::Mirror);
    CHECK(f.tone_below.tone == systems::FillTone::Darken);
    CHECK(f.tone_below.percent == 40);
    for (const systems::EdgeTone& t : {f.tone_above, f.tone_left, f.tone_right}) CHECK(t.tone == systems::FillTone::None);
    for (const int open : {0, 2, 5}) CHECK(&systems::recipe_for(systems::fill_tables(), setting, open, -1, rows) == &systems::open_sky_recipe());
}

TEST_CASE("any recipe the tables hold is chosen by its own name, for tuning") {
    const systems::FillTables t = tables();
    const std::vector<std::uint8_t>& forest = cols;
    const std::string by_backdrop = "a", by_place = "b", open = "open-sky";
    CHECK(&systems::recipe_for(t, by_backdrop, 9, -1, forest) == &recipe_a);  // backdrop 2's, shown on another
    CHECK(&systems::recipe_for(t, by_place, 2, -1, forest) == &recipe_b);     // a place's, outside it
    CHECK(&systems::recipe_for(t, open, 9, -1, forest) == &systems::open_sky_recipe());
}

TEST_CASE("a recipe can end the backdrop above its last row, and below that it's filled from the rows above") {
    systems::FillRecipe r;
    r.rows = 176;
    CHECK(systems::filled_index(rows, r, 5, 175) == 175);
    CHECK(systems::filled_index(rows, r, 5, 176) == 175);  // the first row past its foot, mirrored
    CHECK(systems::filled_index(rows, r, 5, 199) == 152);
    CHECK(systems::filled_index(rows, r, 5, 352) == 0);    // and mirrored again
    CHECK(systems::filled_index(rows, r, 5, -1) == 0);     // above as before
    r.below = {systems::EdgeFill::Band, 150, 175};
    CHECK(systems::filled_index(rows, r, 5, 176) == 175);
    CHECK(systems::filled_index(rows, r, 5, 202) == 150);
    r.below = {systems::EdgeFill::Colour, 0, 0, 9};
    CHECK(systems::filled_index(rows, r, 5, 180) == 9);
}
