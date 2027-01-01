// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include "app/enhanced_view.hpp"
#include "app/session.hpp"
#include "presentation/presenter.hpp"

namespace app {

// Flat out, with no waits, as far as what's written goes, and in a window if it's given one. What it shows is hashed, to hold it to the
// same run. A window's own limit counts: a present can wait for the display. Without one, widescreen's picture is `area`. Then what the
// pictures cost, by stage (presentation::FrameCounters).
// `checks` can hash every picture composed, size included, or in a window everything it showed, read back, and have each picture drawn
// whole: the two runs' hashes are equal if drawing and uploading only what changed shows the same pictures.
struct PictureChecks {
    bool hash = false;
    bool whole = false;
};
int timedemo(Session& game, presentation::Presenter* window, Area area = kGameArea, PictureChecks checks = {});

}  // namespace app
