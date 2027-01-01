// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstdint>

#include "core/map.hpp"
#include "core/program_data.hpp"
#include "core/state.hpp"
#include "systems/step.hpp"

namespace systems {

// cs:5f30, the rising part of a jump. caller_slot is the animation slot the caller left in a register, which cs:5cdb reads.
Step rise_step(core::State& s, const core::ProgramData& program, core::MapView map, std::uint16_t caller_slot);

// The table at ds:7d2f: runs the state the input chose. id is the state, and its slot is id * 2.
Step run_move_state(core::State& s, const core::ProgramData& program, core::MapView map, std::uint8_t id);
constexpr std::uint16_t kGliderLift = 0x6bc6;  // lift left to climb on
constexpr std::uint8_t kGliderRunUp = 0x18;
Step run_glider_state(core::State& s, const core::ProgramData& program, std::uint8_t id);
void rise(core::State& s, const core::ProgramData& program);


// cs:5cdb, on the ground. Also the end of several other movement routines.
Step on_ground(core::State& s, const core::ProgramData& program, core::MapView map, std::uint16_t caller_slot);

// cs:638b: shows the animation entry at position, and moves on.
void show_anim_entry(core::State& s, const core::ProgramData& program, std::uint16_t position);

// cs:6333: speed towards zero.
void slow_down(core::State& s);

// cs:63b5: in the air, with no state's own movement.
void fall(core::State& s);

// cs:5e18 and cs:5e41
void drop_trail_marker(core::State& s);
void drop_trail_marker_at(core::State& s, std::uint16_t x, std::uint16_t y);

}  // namespace systems
