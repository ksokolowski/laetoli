// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstdint>
#include <string>

#include "core/scene.hpp"
#include "core/state.hpp"

namespace systems {

// A dev aid, --pickup-trace: a line for each moving pickup (cs:60fe's) at a page, so its place, life and drawing can be read off.
// Each says the run's step, the frame count, the slot, its kind, x, y, life and blink, the camera, whether the game drew it
// (cs:2779's 0x2000), and whether the page gave it to a wider picture's margin, which reaches a few tiles past the picture.
// page may be null.
std::string pickup_lines(const core::State& s, const core::PageScene* page, std::uint32_t step);

}  // namespace systems
