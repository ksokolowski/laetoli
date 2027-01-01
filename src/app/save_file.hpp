// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "core/scene.hpp"
#include "core/state.hpp"

namespace app {

// A level in play, as a file holds it: what a load needs beyond the game's own files, which it reads again. After Olduvai's saves:
// the plain state whole, with a version and the size it had, so one from another build is refused instead of read askew.
struct SaveData {
    int level = 0;    // the index
    int entered = 0;  // and the one last gone on to
    core::GameState state;
    std::vector<core::SavedCells> wall_cells;
    std::vector<std::uint8_t> palette_now;
    std::vector<std::uint8_t> card;  // the four planes, each byte its difference from the level's as read onto an empty card
    core::SceneCells cells{};        // what the back copy's tiles are, for Enhanced
    core::StatusShown status;
    std::vector<std::uint8_t> map;   // likewise from the level's map as read: what play has changed
    std::uint8_t variant = 0;        // Beginner or Expert
};

std::vector<std::uint8_t> save_bytes(const SaveData& data);
// Nothing for a file that isn't one, is another version's or build's, is cut short or doesn't add up.
std::optional<SaveData> save_from(const std::vector<std::uint8_t>& bytes);

// The player's one save, beside the settings.
std::string save_path();
bool write_save(const std::string& path, const SaveData& data);
std::optional<SaveData> read_save(const std::string& path);
// Whether a load has a file, so "nothing saved" and "can't be read" are told apart.
enum class SaveOnDisk { None, Readable, Unreadable };
SaveOnDisk save_on_disk(const std::string& path);

}  // namespace app
