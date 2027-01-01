// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "core/rng.hpp"

#include "doctest.h"

TEST_CASE("the generator adds, then rotates right by three") {
    core::Rng rng{0x1234};
    CHECK(rng.next() == 0x948f);
    CHECK(rng.value == 0x948f);
}
