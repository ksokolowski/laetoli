// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/places.hpp"
#include "core/game_files.hpp"
#include "core/map.hpp"
#include "core/planar.hpp"
#include "core/program_data.hpp"
#include "core/state.hpp"
#include "core/video.hpp"

namespace systems {

struct Camera {
    std::uint16_t col;
    std::uint16_t row;
    std::uint8_t fine_y;
};

// A level as cs:3ed6 prepares it: its map, the data segment with its tables in place, and VGA memory holding its tile
// copies and backdrop.
class Level {
public:
    // The table at ds:2d96 sends the last two level files to backdrops that don't exist, so they load some other way, if at all.
    static constexpr int kCount = 16;
    static constexpr bool exists(int index) { return index >= 0 && index < kCount; }

    static Level load(const core::GameFiles& files, int index, core::Video& video);

    std::uint8_t map_at(std::uint16_t row, std::uint16_t col) const;
    core::MapView map() { return core::MapView(map_.data()); }
    // The map as play has changed it, for a save, and put back from one. Another size is refused.
    const std::vector<std::uint8_t>& map_bytes() const { return map_; }
    bool set_map_bytes(const std::vector<std::uint8_t>& bytes) {
        if (bytes.size() != map_.size()) return false;
        map_ = bytes;
        return true;
    }
    std::uint8_t variant() const { return data_[core::place::kDifficulty]; }
    int index() const { return index_; }
    const std::uint8_t& data_for_start() const { return data_[0]; }
    void set_variant(std::uint8_t v) { data_[core::place::kDifficulty] = v; }
    core::ProgramData data() const { return core::ProgramData(data_.data()); }
    const core::ProgramData& tables() {
        tables_ = data();
        return tables_;
    }
    const std::vector<std::uint8_t>& palette() const { return palette_; }  // 16 entries, 6 bits a colour

private:
    int index_ = 0;
    core::ProgramData tables_{nullptr};
    std::vector<std::uint8_t> map_;  // a 64 KB segment, as map offsets wrap
    std::size_t map_bytes_ = 0;
    std::vector<std::uint8_t> data_;
    std::vector<std::uint8_t> palette_;
};

// cs:5237, cs:55fc and cs:3af2: the state at the first frame of a level.
// machine_code is the hash cs:932f makes of the machine's BIOS, and rotation a value the program keeps at cs:5: they decide
// which bonus letters a level shows, so they differ between machines.
struct MachineCode {
    std::uint16_t hash = 0x20;
    std::uint8_t rotation = 0;
};

// cs:932f's answer for an index: the bonus letters' and the passwords' code.
std::uint16_t level_code(MachineCode machine, int index);

// What the title leaves behind. Until the title's written, the gates read these from the original.
struct FromTitle {
    std::uint8_t variant = 0;  // ds:b198
    std::uint8_t lives = 2;
    std::uint8_t weapon_reach = 0;
    std::uint16_t clock_low = 0;
    std::uint16_t clock_high = 0;
    std::uint16_t timer_ticks = 0;
    std::uint8_t timer_phase = 0;
    std::uint16_t demo_position = 0;
    std::uint8_t demo_bits = 0;
    std::uint8_t demo_hold = 0;
    bool demo = false;
    std::uint16_t front_page = 0;  // ds:2dd6: with no map before the level, as the last one left it
    std::uint16_t blocks_placed = 0;  // ds:2a74 to ds:2a7a, kept from a level before only by cs:3ef9
    std::uint16_t blocks_gone = 0;
    std::uint16_t food_placed = 0;
    std::uint16_t food_taken = 0;
};
// Rows of VGA memory from an offset, as colours.
core::IndexedFrame frame_from(const core::Planar& vram, std::uint16_t start, int rows = core::IndexedFrame::kHeight, int pan = 0);

core::State start_of_level(Level& level, MachineCode machine = {}, FromTitle title = {}, core::Video* video = nullptr);

// cs:4f5e to cs:0214: the next level after a tally, with what a game carries from one to the next. `ticks` is how long the
// screens between took, which the timer feels.
core::State next_level_state(Level& next, const core::State& previous, MachineCode machine, core::Video* video, int ticks);

// cs:5237 and cs:3af2, for a life lost: the level's records back as they were saved, and the view redrawn at the checkpoint.
void restart_level(core::State& s, const core::ProgramData& data, core::MapView map);
// cs:51df
void clear_tally_counts(core::Records& r);

// The map over the backdrop, through cs:3b88, as a frame. The status bar and sprites aren't drawn yet.
core::IndexedFrame draw_map(const Level& level, Camera camera, core::Planar& vram);

}  // namespace systems
