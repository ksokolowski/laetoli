// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
// The recipes Enhanced fills past each backdrop with, chosen from pictures of each place.
#include <cstring>

#include "core/places.hpp"
#include "systems/backdrop_fill.hpp"

namespace systems {
namespace {

// The forest: its trees mirrored and darkened above and below, so the treetops met upside down read as shade, and the trunks
// below match. Its rows from 176 are black, under the game's bar, so below it's mirrored from row 175.
FillRecipe forest_made() {
    FillRecipe r;
    r.name = "forest";
    r.rows = 176;
    r.tone_above = {FillTone::Darken, 0, 0, 40};
    r.tone_below = {FillTone::Darken, 0, 0, 40};
    return r;
}

const FillRecipe& forest_recipe() {
    static const FillRecipe r = forest_made();
    return r;
}

// Backdrop 4, the feast: an open sky, carried up. Its rows from 176 are one colour, under the game's bar, so below it's mirrored
// from row 175, and darkened as the forest is.
FillRecipe feast_made() {
    FillRecipe r = open_sky_recipe();
    r.name = "feast";
    r.rows = 176;
    r.tone_below = {FillTone::Darken, 0, 0, 40};
    return r;
}

const FillRecipe& feast_recipe() {
    static const FillRecipe r = feast_made();
    return r;
}

FillTables made_tables() {
    FillTables t;
    for (const int open : {0, 2, 5}) t.by_backdrop[open] = &open_sky_recipe();
    t.by_backdrop[1] = &forest_recipe();
    t.by_backdrop[4] = &feast_recipe();
    t.by_backdrop[3] = &mirror_recipe();  // the cave
    return t;
}

}  // namespace

const FillTables& fill_tables() {
    static const FillTables tables = made_tables();
    return tables;
}

int backdrop_number(const core::ProgramData& data) {
    const auto index = data.byte(core::place::kLevelNumber);
    return data.byte(static_cast<std::uint16_t>(core::place::kBackdropLetters + index)) - '0';
}

int place_for(const FillTables& t, int level, int centre_x, int centre_y, int last) {
    const auto inside = [&](const FillPlace& p, int margin) {
        return p.level == level && centre_x >= p.left - margin && centre_x < p.right + margin && centre_y >= p.top - margin && centre_y < p.bottom + margin;
    };
    if (last >= 0 && last < static_cast<int>(t.places.size()) && inside(t.places[static_cast<std::size_t>(last)], kPlaceMargin)) return last;
    for (std::size_t i = 0; i < t.places.size(); ++i) {
        if (inside(t.places[i], 0)) return static_cast<int>(i);
    }
    return -1;
}

const FillRecipe& recipe_for(const FillTables& t, const std::string& setting, int backdrop, int place, const std::vector<std::uint8_t>& backdrop_pixels) {
    if (setting == mirror_recipe().name) return mirror_recipe();
    if (setting == open_sky_recipe().name) return open_sky_recipe();
    for (const FillRecipe* named : t.named) {
        if (setting == named->name) return *named;
    }
    for (const auto& [number, recipe] : t.by_backdrop) {
        if (setting == recipe->name) return *recipe;
    }
    for (const FillPlace& p : t.places) {
        if (setting == p.recipe->name) return *p.recipe;
    }
    if (place >= 0 && place < static_cast<int>(t.places.size())) return *t.places[static_cast<std::size_t>(place)].recipe;
    const auto by = t.by_backdrop.find(backdrop);
    if (by != t.by_backdrop.end()) return *by->second;
    return open_sky(backdrop_pixels) ? open_sky_recipe() : mirror_recipe();
}

}  // namespace systems
