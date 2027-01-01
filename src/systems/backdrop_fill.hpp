// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "core/program_data.hpp"

namespace systems {

inline constexpr int kBackdropRows = 200;

// What Enhanced shows past the level's backdrop, which the game never shows: a recipe, chosen for each backdrop picture and place.
// No way of filling is ruled out; each edge gets what looks right there. A new way is an EdgeFill or FillTone value, its case in
// filled_index or the tone, and a test.

// Where a picture `size` long shows place v of one mirrored at its edges, and mirrored again past that.
inline int mirror(int v, int size) {
    const int period = 2 * size;
    const int at = ((v % period) + period) % period;
    return at < size ? at : period - 1 - at;
}

// How an edge's made-up pixels take the backdrop's. `from` and `to` are rows above and below, columns at the sides.
enum class EdgeFill {
    Mirror,  // the whole backdrop, mirrored and mirrored again
    Carry,   // the edge row or column goes on
    Band,    // rows or columns from..to, mirrored back and forth
    Repeat,  // rows or columns from..to, end to end
    Colour,  // one palette colour
};
struct EdgeRule {
    EdgeFill fill = EdgeFill::Mirror;
    int from = 0;
    int to = 0;
    std::uint8_t colour = 0;
};

// What's done to an edge's made-up pixels once they have colours: Enhanced's picture does it, the black rows don't look.
enum class FillTone { None, FadeTo, Darken };
struct EdgeTone {
    FillTone tone = FillTone::None;
    std::uint8_t colour = 0;  // FadeTo's, reached `length` pixels from the edge
    int length = 0;
    int percent = 0;  // Darken's
};

struct FillRecipe {
    const char* name = "mirror";
    int rows = kBackdropRows;  // the backdrop's rows that are picture: below them is past its foot, as below row 199
    EdgeRule above, below, left, right;
    EdgeTone tone_above, tone_below, tone_left, tone_right;
};

const FillRecipe& mirror_recipe();    // every edge mirrored
const FillRecipe& open_sky_recipe();  // the top row carried up, the rest mirrored

// A backdrop whose top row is one colour is an open sky, as four of the six pictures are.
bool open_sky(const std::vector<std::uint8_t>& backdrop);

// The colour a place shows, (0, 0) the backdrop's top left and anywhere past it. Past a corner, the rule above or below picks the
// row and the side's the column; a colour on either edge wins, above or below first.
std::uint8_t filled_index(const std::vector<std::uint8_t>& backdrop, const FillRecipe& recipe, int x, int y);


// Which recipe fills past a backdrop: by the backdrop's picture, or in a place of a level, or by its name for tuning. Recipes are
// statics, so a recipe's address is what it is. fill_recipes.cpp holds the tables.
struct FillPlace {
    int level = 0;  // the player's number, 1 to 16
    int left = 0;   // map pixels, [left, right) by [top, bottom)
    int top = 0;
    int right = 0;
    int bottom = 0;
    const FillRecipe* recipe = nullptr;
};
struct FillTables {
    std::map<int, const FillRecipe*> by_backdrop;  // by backdrop_number
    std::vector<FillPlace> places;
    std::vector<const FillRecipe*> named;  // chosen by name alone, for tuning
};
const FillTables& fill_tables();

// The level's backdrop picture: its file's last character (cs:3f01), less '0'.
int backdrop_number(const core::ProgramData& data);

inline constexpr int kPlaceMargin = 32;  // map pixels the view's centre must go past a place's edge before it's left

// The place of `level` the view's centre is in: `last`, the one chosen for the page before or -1, until the centre is kPlaceMargin
// past its edge. An index into t.places, or -1 for none.
int place_for(const FillTables& t, int level, int centre_x, int centre_y, int last);

// The recipe: "mirror" mirrors every edge; any recipe's own name, the open sky's or one in the tables, is that one; then the place's,
// then the backdrop's, and for a backdrop the table hasn't, an open sky's or mirrored, by its pixels.
const FillRecipe& recipe_for(const FillTables& t, const std::string& setting, int backdrop, int place, const std::vector<std::uint8_t>& backdrop_pixels);

}  // namespace systems
