// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstdint>

#include "presentation/picture.hpp"

namespace presentation {

// A circle in a picture's game pixels, which may fall between them.
struct Circle {
    double x = 0.0;
    double y = 0.0;
    double radius = 0.0;
};

// `from`, at `scale` of the game's pixels, with what's outside `circle` in `outside`: a pixel's in if its centre is.
void close_in(const Picture& from, int scale, Circle circle, std::uint32_t outside, Picture& out);

}  // namespace presentation
