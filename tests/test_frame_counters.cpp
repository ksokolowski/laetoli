// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include <doctest.h>

#include <string>

#include "presentation/frame_counters.hpp"

using namespace presentation;

TEST_CASE("a page's work is every stage's time but the swap's, which is waiting") {
    FrameCounters counters;
    counters.reset();
    counters.add(Stage::Layers, 1.0);
    counters.add(Stage::Compose, 2.0);
    counters.add(Stage::Upload, 0.5);
    counters.add(Stage::Present, 4.0);  // with the swap in it
    counters.add(Stage::Swap, 3.0);
    counters.end_page();
    counters.add(Stage::Compose, 7.0);
    counters.end_page();
    CHECK(counters.pages() == 2);
    CHECK(counters.stage(Stage::Compose).calls == 2);
    CHECK(counters.stage(Stage::Compose).total_ms == doctest::Approx(9.0));
    CHECK(counters.stage(Stage::Compose).peak_ms == doctest::Approx(7.0));
    const std::string report = counters.report({"renderer test", 1024 * 1024, 3, 2 * 1024 * 1024});
    CHECK(report.find("frame stats: renderer test\n") == 0);
    CHECK(report.find("2 pages; work a page 4.50 ms at the median, 4.50 at 95%, 7.00 at worst (page 1)") != std::string::npos);
    CHECK(report.find("upscaled parts kept: 3, 1.0 MB, at most 2.0 MB") != std::string::npos);
}

TEST_CASE("reset starts the counts again") {
    FrameCounters counters;
    counters.add(Stage::Layers, 1.0);
    counters.end_page();
    counters.reset();
    CHECK(counters.pages() == 0);
    CHECK(counters.stage(Stage::Layers).calls == 0);
}
