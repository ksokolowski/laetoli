// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <memory>
#include <utility>
#include <vector>

namespace systems {

inline constexpr int kTilePixels = 16;
inline constexpr std::size_t kTileArea = 256;

// A background tile as drawn: where the backdrop shows through it, by its kind's mask, its colours mean nothing.
struct LayerTile {
    std::array<std::uint8_t, kTileArea> colour{};
    std::array<std::uint8_t, kTileArea> see_through{};  // 1 where the backdrop shows
    std::uint8_t tile = 0;  // as drawn: an animated one's frame
    std::uint64_t key = 0;  // what it shows, as a number, never 0 once shared: equal keys, equal tiles to the eye
    bool shows_backdrop = false;  // somewhere
};

// A tile as layers hold it: made once and shared, by every place of every page that shows it.
using Tile = std::shared_ptr<const LayerTile>;
// A tile to share, its key and whether it shows the backdrop found.
Tile shared_tile(LayerTile tile);

// A page's tiles by (map column, map row): a rectangle of the map with a place for each cell, most of them taken, so a tile is
// looked up by its place and a page's worth is one run of memory. It reads like a std::map of places to tiles, in such a map's order:
// a column at a time.
class Tiles {
public:
    using Where = std::pair<int, int>;
    using Value = std::pair<Where, const Tile&>;
    class Iterator {
    public:
        using iterator_category = std::input_iterator_tag;
        using value_type = Value;
        using difference_type = std::ptrdiff_t;
        using pointer = void;
        using reference = Value;
        struct Arrow {
            Value value;
            const Value* operator->() const { return &value; }
        };
        Iterator(const Tiles* tiles, std::size_t at) : tiles_(tiles), at_(at) {
            if (at_ < tiles_->at_.size()) {
                const Where where = tiles_->where(at_);
                col_ = where.first - tiles_->col_;
                row_ = where.second - tiles_->row_;
            }
            skip();
        }
        Value operator*() const { return {{tiles_->col_ + col_, tiles_->row_ + row_}, tiles_->at_[at_]}; }
        Arrow operator->() const { return {**this}; }
        Iterator& operator++() {
            step();
            skip();
            return *this;
        }
        bool operator==(const Iterator& o) const { return at_ == o.at_; }
        bool operator!=(const Iterator& o) const { return at_ != o.at_; }

    private:
        // The place kept as it moves, not divided out of at_ each step: the A12's build has no hardware divide.
        void step() {
            ++at_;
            if (++row_ == tiles_->rows_) {
                row_ = 0;
                ++col_;
            }
        }
        void skip() {
            while (at_ < tiles_->at_.size() && tiles_->at_[at_] == nullptr) step();
        }
        const Tiles* tiles_;
        std::size_t at_;
        int col_ = 0;  // from the rectangle's first column
        int row_ = 0;
    };

    Iterator begin() const { return {this, 0}; }
    Iterator end() const { return {this, at_.size()}; }
    Iterator find(Where where) const {
        const Tile* tile = slot(where);
        return tile != nullptr && *tile != nullptr ? Iterator{this, static_cast<std::size_t>(tile - at_.data())} : end();
    }
    std::size_t count(Where where) const {
        const Tile* tile = slot(where);
        return tile != nullptr && *tile != nullptr ? 1 : 0;
    }
    std::size_t size() const;
    // The tile there; std::out_of_range if there's none.
    const Tile& at(Where where) const;
    // The place for the tile there, empty until one is put in it.
    Tile& operator[](Where where);
    // Puts the tile there if the place is empty.
    void emplace(Where where, const Tile& tile) {
        Tile& place = (*this)[where];
        if (place == nullptr) place = tile;
    }
    // Room for columns `left` to `right` of rows `top` to `bottom`, made at once.
    void cover(int left, int top, int right, int bottom);

private:
    const Tile* slot(Where where) const {
        const int c = where.first - col_;
        const int r = where.second - row_;
        return c < 0 || r < 0 || c >= cols_ || r >= rows_ ? nullptr : &at_[static_cast<std::size_t>(c) * static_cast<std::size_t>(rows_) + static_cast<std::size_t>(r)];
    }
    Where where(std::size_t at) const { return {col_ + static_cast<int>(at / static_cast<std::size_t>(rows_)), row_ + static_cast<int>(at % static_cast<std::size_t>(rows_))}; }

    int col_ = 0;
    int row_ = 0;
    int cols_ = 0;
    int rows_ = 0;
    std::vector<Tile> at_;  // a column after another
};

}  // namespace systems
