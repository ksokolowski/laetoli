// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include <doctest.h>

#include "core/timer.hpp"
#include "presentation/ticker.hpp"

using core::kTicksPerFrame;
using core::ticks_to_seconds;
using presentation::kFarBehindSeconds;
using presentation::next_deadline;

TEST_CASE("three ticks last 41.19 ms") {
    CHECK(next_deadline(0.0, 0.0, ticks_to_seconds(kTicksPerFrame)) == doctest::Approx(0.04119).epsilon(0.001));
}

TEST_CASE("waits add up from the deadline, not from when the wait began") {
    const double late = 0.02;
    const double frame = ticks_to_seconds(kTicksPerFrame);
    const double one = next_deadline(0.0, 0.0, frame);
    CHECK(next_deadline(one, one + late, frame) == doctest::Approx(2.0 * frame));
}

TEST_CASE("too far behind starts again from now") {
    const double frame = ticks_to_seconds(kTicksPerFrame);
    const double now = frame + kFarBehindSeconds + 0.001;
    CHECK(next_deadline(0.0, now, frame) == now);
}

TEST_CASE("a page is held for the display only when the game outpaces it, it's behind, and there's time to catch up") {
    using presentation::hold_present;
    const double map = 1.0 / 70.086;
    const double sixty = 1.0 / 60.0;
    CHECK(hold_present(0.009, map, sixty, 0.004, false));
    CHECK_FALSE(hold_present(0.007, map, sixty, 0.004, false));        // not half a refresh behind
    CHECK_FALSE(hold_present(0.009, map, sixty, 0.015, false));        // a presented page's work leaves no time to catch up
    CHECK_FALSE(hold_present(0.009, 0.0, sixty, 0.004, false));        // no page's time yet
    CHECK_FALSE(hold_present(0.009, map, 1.0 / 144.0, 0.004, false));  // the display keeps up
    CHECK_FALSE(hold_present(0.020, ticks_to_seconds(kTicksPerFrame), sixty, 0.004, false));  // a level's page is longer than a refresh
}

// The A13's Video menu: drawing it took 13 ms of a 14 ms pass, so every pass was late, and a held page's work isn't measured, so the
// work stayed the last presented page's. Each pass was held and the picture stopped. Only one in a row is.
TEST_CASE("a held page is never followed by another, so the picture can't stop") {
    using presentation::hold_present;
    const double menu = 1.0 / 70.0;
    const double sixty = 1.0 / 60.0;
    CHECK(hold_present(0.009, menu, sixty, 0.004, false));
    CHECK_FALSE(hold_present(0.009, menu, sixty, 0.004, true));
    int presented = 0;
    bool held = false;
    for (int pass = 0; pass < 100; ++pass) {  // always late, the work as it was before the menu
        held = hold_present(0.012, menu, sixty, 0.004, held);
        if (!held) ++presented;
    }
    CHECK(presented == 50);
}

TEST_CASE("a slide is drawn for when it's seen, and on a slow display a lag later, between two places the game has made") {
    using presentation::slide_at;
    const double map = 1.0 / 70.086;
    const double sixty = 1.0 / 60.0;
    CHECK(slide_at(0.010, 0.0, 1.0 / 30, 1.0 / 144, 0.0) == doctest::Approx(0.3));  // a fast display: when it's seen
    CHECK(slide_at(0.0176, 0.0, map, sixty, 0.0176) == doctest::Approx(0.5));      // seen as late as usual: half way
    CHECK(slide_at(0.0176 - map / 2, 0.0, map, sixty, 0.0176) == doctest::Approx(0.0));  // half a page earlier: its start
    CHECK(slide_at(0.0400, 0.0, map, sixty, 0.0176) == 1.0);                       // never past the place the game's made
    CHECK(slide_at(0.0100, 0.0, 0.0, sixty, 0.0) == 0.0);                          // no page's time yet
}

// The A13 shows each picture a refresh after the one before: a present waits for the last one's flip. The pictures between two
// level pages were placed for a refresh after they began, and were seen a refresh later still (laetoli finding 0083): the page's first
// picture, at 0.58 of the way when seen, was followed by one at 0.59, then by one at 1.0.
TEST_CASE("a picture between pages is a refresh on from the one before, as it's seen") {
    using presentation::between_pages;
    const double page = ticks_to_seconds(kTicksPerFrame);
    const double sixty = 1.0 / 60.0;
    CHECK(between_pages(0.58, 1, sixty, page) == doctest::Approx(0.58 + sixty / page));
    CHECK(between_pages(0.05, 2, 1.0 / 144.0, page) == doctest::Approx(0.05 + 2.0 / 144.0 / page));
    CHECK(between_pages(0.9, 1, sixty, page) == 1.0);  // never past the page it moves to
    CHECK(between_pages(0.3, 1, sixty, 0.0) == 1.0);
}

// Where a present waits for the picture before it to be shown (KMSDRM), one that waited ended at a refresh, and refreshes follow
// from it; a picture presented then is first seen at the next.
TEST_CASE("a picture is seen at the first refresh after its present, on the grid the last wait gave") {
    using presentation::refresh_after;
    const double sixty = 1.0 / 60.0;
    CHECK(refresh_after(10.0, 10.0, sixty) == doctest::Approx(10.0 + sixty));             // presented as it waited: the next
    CHECK(refresh_after(10.0, 10.0 + 2.3 * sixty, sixty) == doctest::Approx(10.0 + 3 * sixty));
    CHECK(refresh_after(0.0, 5.0, sixty) == 0.0);                                         // no refresh known
}

// On the A13 a page's picture is presented about 7 ms after it's due, and seen only at a refresh at least about 10 ms after that.
// Where the refresh after the last picture's comes sooner, it showed the last again, 3 times a second (laetoli finding 0084).
TEST_CASE("one more picture between pages only where the page's own would miss the next refresh, and it would make it") {
    using presentation::fills_refresh;
    using presentation::Refreshes;
    const double sixty = 1.0 / 60.0;
    const Refreshes r{10.0, 0.010, sixty};  // the last picture seen at 10.0, the next refresh at 10.0167
    CHECK_FALSE(fills_refresh(r, 9.995, 0.005, 9.999, 0.007));  // presented at 10.006, 10.7 ms before: in time
    CHECK(fills_refresh(r, 9.995, 0.005, 10.002, 0.007));       // at 10.009, 7.7 ms before: missed, and this one makes it
    CHECK_FALSE(fills_refresh(r, 10.001, 0.006, 10.002, 0.007)); // this one too late for it as well
    CHECK_FALSE(fills_refresh(r, 10.003, 0.001, 10.002, 0.007)); // the page is due already
    CHECK_FALSE(fills_refresh(Refreshes{0.0, 0.010, sixty}, 9.995, 0.005, 10.002, 0.007));  // no refresh known: as before
}

// On the A13 a picture presented less than about 10 ms before a refresh is seen at the one after (laetoli finding 0084).
TEST_CASE("a picture is seen at the first refresh at least the lead after its present, and after the last picture's") {
    using presentation::Refreshes;
    using presentation::seen_when;
    const double sixty = 1.0 / 60.0;
    const Refreshes r{10.0, 0.010, sixty};
    CHECK(seen_when(r, 9.990) == doctest::Approx(10.0 + sixty));      // waits for the last to be seen, then the next
    CHECK(seen_when(r, 10.005) == doctest::Approx(10.0 + sixty));     // 11.7 ms before the next: makes it
    CHECK(seen_when(r, 10.008) == doctest::Approx(10.0 + 2 * sixty)); // 8.7 ms before: the one after
}
