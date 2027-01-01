// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include <cstdint>

#include "doctest.h"
#include "systems/sprites.hpp"

TEST_CASE("the wider picture's bob: a bonus past the view goes on as the game's own would") {
    // cs:6114's arithmetic, as list_bonuses has it.
    int count = 0;
    int y = 0;
    for (int from = 0; from < systems::kBobSteps; ++from) {
        int c = count;
        int at = y;
        for (int steps = 0; steps <= 2 * systems::kBobSteps; ++steps) {
            CHECK(systems::margin_bob_offset(static_cast<std::uint8_t>(count), steps) == at - y);
            int bob = c + 1;
            if (bob >= 4) bob = 1 - bob;
            c = bob;
            at += bob;
        }
        int bob = count + 1;
        if (bob >= 4) bob = 1 - bob;
        count = bob;
        y += bob;
    }
    CHECK(systems::margin_bob_offset(0x40, 3) == 0);
}
