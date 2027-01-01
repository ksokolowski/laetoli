// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "systems/rising_walls.hpp"

#include <cstddef>
#include <utility>

#include "core/word.hpp"
#include "systems/draw_tiles.hpp"

namespace systems {
namespace {

using core::wrap16;

constexpr std::uint16_t kWalls = 0x83f3, kWallBytes = 0xa;
constexpr int kWallCount = 0xf;
constexpr std::uint16_t kCell = 0, kWidth = 2, kHeight = 3, kTrigger = 4, kSource = 6, kRows = 8;
constexpr std::uint16_t kNoWall = 0xffff, kRising = 0xfffe, kRow = 0x100;
constexpr std::uint16_t kTriggerReach = 8;
constexpr std::uint8_t kShakeWhileRising = 7;
constexpr std::uint8_t kClearTile = 0;

std::uint16_t wall_at(int i) { return static_cast<std::uint16_t>(kWalls + i * kWallBytes); }

void put_tile(core::State& s, const core::ProgramData& data, core::MapView map, std::uint16_t cell, std::uint8_t tile) {
    map.set(cell, tile);
    if (draw_changed_tile(s, data, tile, cell)) s.tiles_animate = 1;  // cs:653d
}

// cs:5427: up a row, every fourth frame. The row left under it comes from ds:[wall+6] in the free segment, not from cs:41ca's list as it
// looks, as cs:5237 copies the records saved before cs:41ca over its pointers, leaving the level file's 0xffff. Nothing writes that far up the
// segment in any level's capture, so it reads 0: a clear tile.
void rise(core::State& s, const core::ProgramData& data, core::MapView map, std::uint16_t wall) {
    core::Records& r = s.records;
    const std::uint8_t width = r.b(wrap16(wall + kWidth));
    const std::uint8_t height = r.b(wrap16(wall + kHeight));
    const std::uint16_t top = wrap16(r.w(wrap16(wall + kCell)) - kRow);
    for (int row = 0; row < height; ++row) {
        for (int col = 0; col < width; ++col) {
            const auto cell = wrap16(top + row * kRow + col);
            put_tile(s, data, map, cell, map.at(wrap16(cell + kRow)));
        }
    }
    r.set_w(wrap16(wall + kCell), top);
    for (int col = 0; col < width; ++col) put_tile(s, data, map, wrap16(top + height * kRow + col), kClearTile);
    r.set_w(wrap16(wall + kSource), wrap16(r.w(wrap16(wall + kSource)) - width));
    const auto left = static_cast<std::uint8_t>(r.b(wrap16(wall + kRows)) - 1);
    r.set_b(wrap16(wall + kRows), left);
    if (left == 0) r.set_w(wrap16(wall + kTrigger), kNoWall);
}

}  // namespace

void save_rising_walls(core::State& s, core::MapView map) {
    const core::Records& r = s.records;
    s.wall_cells.clear();
    for (int i = 0; i < kWallCount; ++i) {
        const std::uint16_t wall = wall_at(i);
        const std::uint16_t cell = r.w(wrap16(wall + kCell));
        if (cell == kNoWall) continue;
        const std::uint8_t rows = r.b(wrap16(wall + kRows));
        core::SavedCells saved{wrap16(cell - rows * kRow), r.b(wrap16(wall + kWidth)), static_cast<std::uint8_t>(r.b(wrap16(wall + kHeight)) + rows), {}};
        for (int row = 0; row < saved.rows; ++row) {
            for (int col = 0; col < saved.width; ++col) saved.cells.push_back(map.at(wrap16(saved.at + row * kRow + col)));
        }
        s.wall_cells.push_back(std::move(saved));
    }
}

void restore_rising_walls(const core::State& s, core::MapView map) {
    for (const core::SavedCells& saved : s.wall_cells) {
        std::size_t next = 0;
        for (int row = 0; row < saved.rows; ++row) {
            for (int col = 0; col < saved.width; ++col) map.set(wrap16(saved.at + row * kRow + col), saved.cells[next++]);
        }
    }
}

void check_rising_walls(core::State& s, const core::ProgramData& data, core::MapView map) {
    core::Records& r = s.records;
    const auto here = static_cast<std::uint16_t>((core::sar4(s.player_y) & 0xff) << 8 | (core::sar4(s.player_x) & 0xff));
    for (int i = 0; i < kWallCount; ++i) {
        const std::uint16_t wall = wall_at(i);
        const std::uint16_t trigger = r.w(wrap16(wall + kTrigger));
        if (trigger == kNoWall) continue;
        if (trigger == kRising) {
            s.shake_left = kShakeWhileRising;
            if ((s.frame_count & 3) == 0) rise(s, data, map, wall);
        } else if (wrap16(here - trigger) <= kTriggerReach) {
            r.set_w(wrap16(wall + kTrigger), kRising);
            s.shake_left = kShakeWhileRising;
        }
    }
}

}  // namespace systems
