// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include "core/state.hpp"
#include "systems/step.hpp"

namespace systems {

// cs:0dc1: this frame's inputs. Playing the recording, each word is a set of inputs and how long to hold them.
// Otherwise they come from the keys, and are recorded the same way over the recording.
// NotWritten when a joystick is there to read, at cs:0d6b.
Step read_input(core::State& s);

}  // namespace systems
