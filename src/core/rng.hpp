// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstdint>

namespace core {

// The game's generator, cs:26cf.
struct Rng {
    std::uint16_t value;

    std::uint16_t next();
};

}  // namespace core
