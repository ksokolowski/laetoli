// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <array>
#include <cstdint>

#include "core/places.hpp"
#include "core/program_data.hpp"

namespace systems {

// What the program decides by asking which level it's on, in one place. Code asks these, never the level's number.
struct LevelRules {
    std::uint16_t rubble = 0x134;           // cs:8ae0
    std::uint16_t last_blow_kind = 0xe5;    // cs:8b0a
    int last_blow_count = 4;
    bool has_tree_enemy = false;            // cs:682c
    bool has_castle_enemy = false;          // cs:6844
    bool fear_ends_charge = false;          // cs:7669, cs:7d9b
    bool pacers_flagged = false;            // cs:7ea9
    bool tally_may_double = false;          // cs:40a8: and only if its entry in the table at ds:2cf6 says so
    bool ends_with_tally = false;           // cs:4cba
    bool falling_ends_game = false;         // cs:5b18
    int secret_exit_to = -1;                // cs:882a: ds:2d8a before the exit's own step on, if it changes
    bool has_map_before = false;            // cs:019e
    bool leaves_by_table = false;           // cs:4c79: kind 0x102 goes where this level's entry says, wiping
    bool keeps_counts = false;              // cs:3ef9: half of what's placed and all of what's gone, from the level before
};

inline LevelRules rules_of_level(int number) {
    LevelRules r;
    constexpr std::array<std::uint16_t, 4> kRubbleExceptions = {3, 0x132, 7, 0x12c};
    if (number == kRubbleExceptions[0]) r.rubble = kRubbleExceptions[1];
    if (number == kRubbleExceptions[2] || number == 6) r.rubble = kRubbleExceptions[3];
    if (number == 8) {
        r.last_blow_kind = 0x136;
        r.last_blow_count = 2;
    }
    r.has_tree_enemy = number == 5;
    r.has_castle_enemy = number == 9;
    r.fear_ends_charge = number == 5;
    r.pacers_flagged = number == 6;
    r.tally_may_double = number < 0xa;
    r.ends_with_tally = number < 0xa;
    r.has_map_before = number < 0xa;
    r.leaves_by_table = number < 0xa;
    r.keeps_counts = number > 0xa;
    r.falling_ends_game = number == 0xe;
    if (number == 2) r.secret_exit_to = 0xc;
    if (number == 0xd) r.secret_exit_to = 2;
    if (number == 6) r.secret_exit_to = 0xe;
    if (number == 0xf) r.secret_exit_to = 6;
    return r;
}

// cs:0163: levels 9 and 10 begin with a screen of their own in the first variant. Not written.
inline bool has_castle_screen(int number, std::uint8_t variant) { return (number == 8 || number == 9) && variant == 0; }

// cs:4c7e: the first entry from ds:2cf6 that holds this level. Levels with none read on through what follows the table.
inline std::uint8_t entry_leading_to(const core::ProgramData& data, int number) {
    constexpr std::uint16_t kWayOuts = 0x2cf6;
    std::uint16_t at = kWayOuts;
    while (data.byte(at) != number) ++at;
    return static_cast<std::uint8_t>(at - kWayOuts);
}

// cs:4c8f: where this level's entry from ds:2cf6 leads.
inline std::uint8_t way_out_of(const core::ProgramData& data, int number) {
    constexpr std::uint16_t kWayOuts = 0x2cf6;
    return data.byte(static_cast<std::uint16_t>(kWayOuts + number));
}

// The level's number, ds:2d8a, as the rest of this file needs it.
inline LevelRules rules_of(const core::ProgramData& data) { return rules_of_level(data.byte(core::place::kLevelNumber)); }

}  // namespace systems
