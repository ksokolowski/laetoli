// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstdint>
#include <functional>
#include <vector>

namespace systems {

// cs:91cf: towards the target by 2 a pass, with a retrace each 32 entries.
void fade_in_colours(std::vector<std::uint8_t>& dac, int colours, const std::uint8_t* target, const std::function<void()>& retrace);
// cs:9286. What it ors in holds the entry's old first colour too, which keeps it going a pass longer.
void fade_out_colours(std::vector<std::uint8_t>& dac, int colours, const std::function<void()>& retrace);

}  // namespace systems
