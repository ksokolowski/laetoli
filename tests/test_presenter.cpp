// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
// What only a window runs. The gates compare pages, and they never reach these, so a mistake here shows first to a player.
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <vector>

#include "core/planar.hpp"
#include "doctest.h"
#include "presentation/kept_budget.hpp"
#include "presentation/presenter.hpp"
#include "set_env.hpp"

TEST_CASE("a picture style reads the wider spawn setting, and its cache doesn't see it") {
    const presentation::PictureStyle game = presentation::picture_style({{"aspect", "widescreen"}});
    const presentation::PictureStyle wider = presentation::picture_style({{"aspect", "widescreen"}, {"spawn_view", "picture"}});
    CHECK_FALSE(game.spawn_by_picture);
    CHECK(wider.spawn_by_picture);
    CHECK(wider == game);
}

TEST_CASE("a picture of another size, and the game's page after it") {
    set_env("SDL_VIDEODRIVER", "dummy");
    presentation::Presenter presenter("test");
    REQUIRE(presenter.ok());
    constexpr int kWidth = 640, kHeight = 480;
    const std::vector<std::uint8_t> pixels(static_cast<std::size_t>(kWidth) * kHeight, 15);
    std::vector<std::uint8_t> greys(48);
    for (std::size_t i = 0; i < greys.size(); ++i) greys[i] = static_cast<std::uint8_t>(i / 3 * 4);
    presenter.show_big(pixels, kWidth, kHeight, greys);
    presenter.show_big(pixels, kWidth, kHeight, greys);
    const auto page = std::make_unique<core::IndexedFrame>();
    presenter.show(*page, greys);
    CHECK(presenter.ok());
}

TEST_CASE("Classic's page grows by whole numbers, Enhanced's as big as it fits, both centred with their shape kept") {
    using presentation::fitted;
    const auto same = [](presentation::Placed a, presentation::Placed b) { return a.x == b.x && a.y == b.y && a.width == b.width && a.height == b.height; };
    CHECK(same(fitted(1280, 720, 320, 200, true), {160, 60, 960, 600}));   // the TrimUI's panel: bars all round
    CHECK(same(fitted(1280, 720, 320, 200, false), {64, 0, 1152, 720}));   // only at the sides
    CHECK(same(fitted(1920, 1080, 320, 200, true), {160, 40, 1600, 1000}));
    CHECK(same(fitted(1920, 1080, 320, 200, false), {96, 0, 1728, 1080}));
    CHECK(same(fitted(1920, 1080, 640, 480, false), {240, 0, 1440, 1080}));  // the end's picture, 4:3
    CHECK(same(fitted(320, 200, 640, 480, true), {26, 0, 267, 200}));       // no whole number fits: it's made to fit
    CHECK(same(fitted(0, 200, 320, 200, false), {}));
}

TEST_CASE("4:3 shows the page as a 4:3 screen did, Classic's by whole numbers of 320 by 240; stretch fills the window") {
    using presentation::fitted;
    using presentation::Shape;
    const auto same = [](presentation::Placed a, presentation::Placed b) { return a.x == b.x && a.y == b.y && a.width == b.width && a.height == b.height; };
    CHECK(same(fitted(640, 480, 320, 200, true, Shape::FourThree), {0, 0, 640, 480}));       // a 640x480 handheld, filled
    CHECK(same(fitted(720, 720, 320, 200, true, Shape::FourThree), {40, 120, 640, 480}));
    CHECK(same(fitted(1024, 600, 320, 200, true, Shape::FourThree), {192, 60, 640, 480}));
    CHECK(same(fitted(1024, 600, 320, 200, false, Shape::FourThree), {112, 0, 800, 600}));   // Enhanced: as big as fits
    CHECK(same(fitted(1920, 1080, 320, 200, true, Shape::FourThree), {320, 60, 1280, 960}));
    CHECK(same(fitted(1920, 1080, 640, 480, true, Shape::FourThree), fitted(1920, 1080, 640, 480, true)));  // the end's picture is 4:3 already
    CHECK(same(fitted(1024, 600, 320, 200, true, Shape::Stretch), {0, 0, 1024, 600}));
    CHECK(same(fitted(0, 600, 320, 200, true, Shape::Stretch), {}));
}

TEST_CASE("a picture style reads the screen's shape, and its cache doesn't see it") {
    using presentation::picture_style;
    using presentation::Shape;
    CHECK(picture_style({}).shape == Shape::Keep);
    CHECK(picture_style({{"aspect", "4:3"}}).shape == Shape::FourThree);
    CHECK(picture_style({{"aspect", "stretch"}}).shape == Shape::Stretch);
    CHECK(picture_style({{"aspect", "widescreen"}}).shape == Shape::Keep);
    CHECK(picture_style({{"aspect", "widescreen"}}).wide);
    CHECK(picture_style({{"aspect", "4:3"}}) == picture_style({}));
}

TEST_CASE("widescreen shows as much of the world as fills the window, at a whole scale until that's past the most it shows") {
    using presentation::world_area;
    const auto is = [](std::pair<int, int> a, int w, int h) { return a.first == w && a.second == h; };
    CHECK(is(world_area(1280, 720), 426, 240));   // the TrimUI: ×3
    CHECK(is(world_area(640, 480), 320, 240));    // the A12
    CHECK(is(world_area(1920, 1080), 384, 216));
    CHECK(is(world_area(2560, 1080), 512, 216));  // 21:9
    CHECK(is(world_area(3440, 1440), 491, 205));
    CHECK(is(world_area(3840, 1080), 768, 216));  // 32:9, ×5 now within the most
    CHECK(is(world_area(5120, 1440), 731, 205));
    CHECK(is(world_area(720, 720), 344, 344));    // square: ×2 would be 360 by 360, past 344
    CHECK(is(world_area(480, 480), 344, 344));    // ×1 would be 480 by 480
    CHECK(is(world_area(5760, 1080), 768, 200));  // past the most both ways: the game's 200 rows fill the height
    CHECK(is(world_area(1080, 1920), 320, 344));  // portrait: the game's 320 fill the width
    CHECK(is(world_area(300, 200), 320, 200));    // smaller than the game
    CHECK(is(world_area(0, 0), 320, 200));
    // Square screens are filled.
    const presentation::Placed square = presentation::fitted(480, 480, 344, 344, false);
    CHECK((square.width == 480 && square.height == 480));
}

TEST_CASE("a screen that isn't a level's takes the area's shape with the screen's 320 across or 200 down") {
    using presentation::screen_area;
    const auto is = [](std::pair<int, int> a, int w, int h) { return a.first == w && a.second == h; };
    CHECK(is(screen_area({344, 344}), 320, 320));  // 720 by 720: the width met, filled above and below
    CHECK(is(screen_area({320, 240}), 320, 240));  // 4:3
    CHECK(is(screen_area({344, 215}), 320, 200));  // 16:10: exactly the screen
    CHECK(is(screen_area({426, 240}), 355, 200));  // 16:9: the height met, filled at the sides
    CHECK(is(screen_area({466, 200}), 466, 200));
    CHECK(is(screen_area({320, 200}), 320, 200));
    CHECK(is(screen_area({0, 0}), 320, 200));
}

TEST_CASE("Enhanced keeps a quarter of the free memory in upscaled parts, within its least and most") {
    using presentation::kept_budget_of;
    constexpr std::size_t kMb = 1024 * 1024;
    CHECK(kept_budget_of(114 * kMb) == 114 * kMb / 4);  // the A12 with its menu up
    CHECK(kept_budget_of(40 * kMb) == 24 * kMb);
    CHECK(kept_budget_of(900 * kMb) == 96 * kMb);
    CHECK(kept_budget_of(0) == 96 * kMb);  // where the system doesn't say
}
