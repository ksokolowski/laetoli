// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include "core/map.hpp"
#include "core/program_data.hpp"
#include "core/state.hpp"
#include "systems/step.hpp"

namespace systems {

// cs:4907: moves the platforms, lists those on screen, and carries the player on one.
Step move_platforms(core::State& s, const core::ProgramData& data, core::MapView map);

}  // namespace systems
