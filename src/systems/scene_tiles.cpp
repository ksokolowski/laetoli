// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "systems/scene_tiles.hpp"

#include <algorithm>
#include <stdexcept>

namespace systems {

std::size_t Tiles::size() const {
    return static_cast<std::size_t>(std::count_if(at_.begin(), at_.end(), [](const Tile& tile) { return tile != nullptr; }));
}

const Tile& Tiles::at(Where where) const {
    const Tile* tile = slot(where);
    if (tile == nullptr || *tile == nullptr) throw std::out_of_range("no tile there");
    return *tile;
}

Tile& Tiles::operator[](Where where) {
    constexpr int kSpare = 4;  // a place asked for past the rectangle is seldom the last
    if (slot(where) == nullptr) {
        if (at_.empty()) {
            cover(where.first, where.second, where.first, where.second);
        } else {
            cover(std::min(col_, where.first - kSpare), std::min(row_, where.second - kSpare), std::max(col_ + cols_ - 1, where.first + kSpare),
                  std::max(row_ + rows_ - 1, where.second + kSpare));
        }
    }
    const int c = where.first - col_;
    const int r = where.second - row_;
    return at_[static_cast<std::size_t>(c) * static_cast<std::size_t>(rows_) + static_cast<std::size_t>(r)];
}

void Tiles::cover(int left, int top, int right, int bottom) {
    if (!at_.empty()) {
        left = std::min(left, col_);
        top = std::min(top, row_);
        right = std::max(right, col_ + cols_ - 1);
        bottom = std::max(bottom, row_ + rows_ - 1);
        if (left == col_ && top == row_ && right == col_ + cols_ - 1 && bottom == row_ + rows_ - 1) return;
    }
    const int cols = right - left + 1;
    const int rows = bottom - top + 1;
    std::vector<Tile> grown(static_cast<std::size_t>(cols) * static_cast<std::size_t>(rows));
    std::size_t i = 0;
    for (int c = 0; c < cols_; ++c) {
        for (int r = 0; r < rows_; ++r, ++i) {
            if (at_[i] == nullptr) continue;
            grown[static_cast<std::size_t>(col_ + c - left) * static_cast<std::size_t>(rows) + static_cast<std::size_t>(row_ + r - top)] = std::move(at_[i]);
        }
    }
    at_ = std::move(grown);
    col_ = left;
    row_ = top;
    cols_ = cols;
    rows_ = rows;
}

}  // namespace systems
