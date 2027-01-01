// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "systems/backdrop_fill.hpp"

#include <algorithm>
#include <optional>

#include "core/planar.hpp"

namespace systems {
namespace {

constexpr int kWidth = core::IndexedFrame::kWidth;

// The row or column of `size` that place v takes, by the rule of the edge it's past, or none for a colour.
std::optional<int> source(const EdgeRule& before, const EdgeRule& after, int v, int size) {
    if (v >= 0 && v < size) return v;
    const bool first = v < 0;
    const EdgeRule& rule = first ? before : after;
    const int d = first ? -1 - v : v - size;  // 0 for the first place past the edge
    const int n = rule.to - rule.from + 1;
    switch (rule.fill) {
        case EdgeFill::Mirror: return mirror(v, size);
        case EdgeFill::Carry: return first ? 0 : size - 1;
        case EdgeFill::Band: return first ? rule.from + mirror(d, n) : rule.to - mirror(d, n);
        case EdgeFill::Repeat: return first ? rule.to - d % n : rule.from + d % n;
        case EdgeFill::Colour: return std::nullopt;
    }
    return mirror(v, size);
}

std::uint8_t colour_past(const EdgeRule& before, const EdgeRule& after, int v) { return v < 0 ? before.colour : after.colour; }

FillRecipe open_sky_made() {
    FillRecipe r;
    r.name = "open-sky";
    r.above = {EdgeFill::Carry};
    return r;
}

}  // namespace

const FillRecipe& mirror_recipe() {
    static const FillRecipe recipe;
    return recipe;
}

const FillRecipe& open_sky_recipe() {
    static const FillRecipe recipe = open_sky_made();
    return recipe;
}

bool open_sky(const std::vector<std::uint8_t>& backdrop) {
    return std::all_of(backdrop.begin(), backdrop.begin() + kWidth, [&](std::uint8_t colour) { return colour == backdrop[0]; });
}

std::uint8_t filled_index(const std::vector<std::uint8_t>& backdrop, const FillRecipe& recipe, int x, int y) {
    const std::optional<int> row = source(recipe.above, recipe.below, y, recipe.rows);
    if (!row) return colour_past(recipe.above, recipe.below, y);
    const std::optional<int> column = source(recipe.left, recipe.right, x, kWidth);
    if (!column) return colour_past(recipe.left, recipe.right, x);
    return backdrop[static_cast<std::size_t>(*row) * kWidth + static_cast<std::size_t>(*column)];
}

}  // namespace systems
