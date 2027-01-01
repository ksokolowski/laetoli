// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include "core/state.hpp"

namespace systems {

// cs:64fa: the player's touched a sparkle tile, so the first free sparkle starts from there.
void start_sparkle(core::State& s);
// Whether cs:54ab has any to run.
bool any_sparkle(const core::State& s);
// cs:54ab: each sparkle's next step, drawn as one pixel on the back page.
void run_sparkles(core::State& s);

}  // namespace systems
