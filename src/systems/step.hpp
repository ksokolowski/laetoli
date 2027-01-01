// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstdint>

#include "core/state.hpp"

namespace systems {

// NotWritten stops the program with the routine's address: a path the original takes and this engine can't yet.
// LevelLeft: the frame loop is over with no tally, ds:2d8a says where to, and the view is wiped (cs:30c6).
// LevelEnded: the frame loop is over, and LevelEnd takes it from there. LifeLost: likewise for LifeLost.
// GameOver: no lives left, for cs:9b23. GameEnded: falling off level 15, for cs:5034.
enum class Step { Done, NotWritten, LevelEnded, LevelLeft, LifeLost, GameOver, GameEnded };

inline Step not_written(core::State& s, std::uint16_t routine) {
    s.stopped_at = routine;
    return Step::NotWritten;
}

}  // namespace systems
