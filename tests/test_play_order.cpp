// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
// When a window's run reads the keys, against the original's: its loop reads them at its head, after the wait, and flips the page
// they made about 6 ms later. Read before the wait instead, a key waited a whole pass more, about 41 ms on a level (laetoli finding
// 0083). And with smooth motion, the first picture of the page they made is placed where things are when it's seen, as the pictures
// after it are, not where the page before had them. And the window's title names the level only in a game. Exits 77 without the
// game's files.
#define DOCTEST_CONFIG_IMPLEMENT
#include <doctest.h>

#include <cstdlib>
#include <filesystem>
#include <memory>
#include <string>
#include <variant>

#include "app/enhanced_view.hpp"
#include "app/play_loop.hpp"
#include "app/session.hpp"
#include "core/game_files.hpp"
#include "core/video.hpp"
#include "presentation/picture.hpp"
#include "systems/level.hpp"

namespace {
const char* game_dir() { return std::getenv("LAETOLI_GAME_DATA"); }
}  // namespace

TEST_CASE("a level's keys are read after the wait, right before the page that uses them") {
    auto opened = core::GameFiles::open(game_dir());
    REQUIRE(std::holds_alternative<core::GameFiles>(opened));
    const auto& files = std::get<core::GameFiles>(opened);
    auto video = std::make_unique<core::Video>();
    const systems::MachineCode machine{0xe192, 3};
    systems::Level level = systems::Level::load(files, 0, *video);
    core::State state = systems::start_of_level(level, machine, app::played_title(), video.get());
    app::Session game(files, *video, machine, std::move(level), std::move(state));
    std::string order;  // s a page shown, w a wait, k the keys read
    app::PlayHooks hooks;
    hooks.show = [&](const presentation::MenuCanvas*, std::uint32_t) { order += 's'; };
    hooks.wait = [&](double) { order += 'w'; };
    int reads = 0;
    hooks.poll = [&](std::vector<std::uint8_t>&, bool) {
        order += 'k';
        return ++reads < 40;
    };
    app::KeyLog log;
    CHECK(app::run_play(game, hooks, log) == app::PlayEnd::Left);
    REQUIRE(reads == 40);
    for (std::size_t at = order.find('k'); at != std::string::npos; at = order.find('k', at + 1)) {
        CHECK_MESSAGE(at > 0, order);
        if (at > 0) CHECK_MESSAGE(order[at - 1] == 'w', order.substr(at > 6 ? at - 6 : 0, 8));
    }
}

TEST_CASE("with smooth motion, a level page's first picture is where things are when it's seen") {
    auto opened = core::GameFiles::open(game_dir());
    REQUIRE(std::holds_alternative<core::GameFiles>(opened));
    const auto& files = std::get<core::GameFiles>(opened);
    auto video = std::make_unique<core::Video>();
    const systems::MachineCode machine{0xe192, 3};
    systems::Level level = systems::Level::load(files, 0, *video);
    core::State state = systems::start_of_level(level, machine, app::played_title(), video.get());
    app::Session game(files, *video, machine, std::move(level), std::move(state));
    presentation::PictureStyle style;
    style.enhanced = true;
    style.profile = "xbrf";
    style.scale = 2;
    constexpr double kSeen = 0.4;  // the page is seen 0.4 of a page after it's due
    app::EnhancedView view;
    int moving = 0;
    int moved = 0;
    app::PlayHooks hooks;
    hooks.show = [&](const presentation::MenuCanvas*, std::uint32_t) {
        if (!game.shows_a_level()) return;
        view.shown_late(kSeen, false);
        const presentation::Picture first = view.take(game, style, app::kGameArea);
        if (!view.moving()) return;
        ++moving;
        const presentation::Picture seen = view.towards(kSeen);
        CHECK(first.rgba == seen.rgba);
        if (view.towards(0.0).rgba != seen.rgba) ++moved;
        view.arrived();
    };
    hooks.wait = [](double) {};
    int reads = 0;
    hooks.poll = [&](std::vector<std::uint8_t>& codes, bool) {
        if (++reads == 10) codes.push_back(0x4d);  // right, held: the player walks and the camera follows
        return reads < 120;
    };
    app::KeyLog log;
    CHECK(app::run_play(game, hooks, log) == app::PlayEnd::Left);
    CHECK(moving > 20);
    CHECK(moved > 10);  // so the check above could fail
}

TEST_CASE("the window's title names the level in a game, and not on the title") {
    auto opened = core::GameFiles::open(game_dir());
    REQUIRE(std::holds_alternative<core::GameFiles>(opened));
    const auto& files = std::get<core::GameFiles>(opened);
    auto video = std::make_unique<core::Video>();
    const systems::MachineCode machine{0xe192, 3};
    systems::Level level = systems::Level::load(files, 0, *video);
    core::State state = systems::start_of_level(level, machine, app::played_title(), video.get());
    app::Session game(files, *video, machine, std::move(level), std::move(state));
    CHECK(game.window_title() == "Laetoli: Level 1, Brown Rocks");
    game.leave_to_title();
    CHECK(game.window_title() == "Laetoli");
}

int main(int argc, char** argv) {
    if (game_dir() == nullptr || !std::filesystem::exists(std::filesystem::path(game_dir()) / "PRE2.SQZ")) return 77;
    doctest::Context context(argc, argv);
    return context.run();
}
