// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include "presentation/canvas.hpp"

namespace presentation {

// The menu's pointer, as Olduvai's: a bone drawn smooth at the canvas's own pixels, a shaft and two knobs at each end, about two
// capitals wide. `right` is its right edge and `middle` its centre line, both our pixels; `cap` is the rows' capital, our pixels.
void draw_bone(Canvas& canvas, float right, float middle, float cap);

}  // namespace presentation
