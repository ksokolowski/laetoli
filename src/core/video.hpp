// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/planar.hpp"
#include "core/scene.hpp"

namespace core {

// VGA memory, and the files that drawing reads from.
struct Video {
    Planar vram;
    std::vector<std::uint8_t> sprites;  // each frame's planes in turn: its mask, then four, as cs:2e73 lays them out
    std::vector<std::size_t> sprite_at;  // by frame
    std::vector<std::uint8_t> fonts;     // ALLFONTS, which holds the status bar too
    std::vector<std::uint8_t> front_tiles;  // a whole segment, as its offsets wrap
    Scene scene;  // what the level's pages show, as drawn
};

}  // namespace core
