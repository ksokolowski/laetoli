// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include <doctest.h>

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "app/key_log.hpp"

namespace fs = std::filesystem;

namespace {

fs::path temp_path() {
    static int seen = 0;
    return fs::temp_directory_path() / ("laetoli_key_log_" + std::to_string(std::rand()) + "_" + std::to_string(seen++) + ".jsonl");
}

struct TempFile {
    fs::path path = temp_path();
    ~TempFile() {
        std::error_code ignored;
        fs::remove(path, ignored);
    }
};

}  // namespace

TEST_CASE("a log keeps the spawn setting and each page's view") {
    TempFile file;
    app::KeyLog log;
    log.level = 4;
    log.year = 1995;
    log.cheats = true;
    log.spawn_by_picture = true;
    log.events.push_back({3, 0x4d});
    log.record_page(3, {2, 3, 4, 5});
    log.record_page(4, {6, 7, 8, 9});
    log.record_page(4, {6, 7, 8, 10});
    REQUIRE(log.save(file.path.string()));

    app::KeyLog loaded;
    REQUIRE(loaded.load(file.path.string()));
    CHECK(loaded.level == 4);
    CHECK(loaded.year == 1995);
    CHECK(loaded.cheats);
    CHECK(loaded.spawn_by_picture);
    REQUIRE(loaded.pages.size() == 2);
    const core::SpawnView at_four = loaded.page_view(4);
    CHECK(at_four.left == 6);
    CHECK(at_four.right == 7);
    CHECK(at_four.up == 8);
    CHECK(at_four.down == 10);
    CHECK(loaded.page_view(5).left == 0);
}

TEST_CASE("an older log has no spawn view, and the game's own stands in") {
    TempFile file;
    {
        std::ofstream out(file.path);
        out << "{\"laetoli_keys\":1,\"level\":0,\"mode\":\"level\",\"year\":1995,\"cheats\":0}\n";
        out << "{\"step\":3,\"code\":77}\n";
    }
    app::KeyLog loaded;
    REQUIRE(loaded.load(file.path.string()));
    CHECK_FALSE(loaded.spawn_by_picture);
    CHECK(loaded.pages.empty());
    CHECK(loaded.page_view(3).left == 0);
}

TEST_CASE("a run taken from the original keeps its start, its steps in the frame loop and its machine's ticks") {
    TempFile file;
    app::KeyLog log;
    log.from_title = {0, 2, 20, 299, 0, 2421, 1, 6, 0, 0};
    log.steps_in_frame_loop = true;
    log.machine_ticks = {238, 239};
    log.events.push_back({38, 0x27});
    REQUIRE(log.save(file.path.string()));

    app::KeyLog loaded;
    REQUIRE(loaded.load(file.path.string()));
    CHECK(loaded.from_title == log.from_title);
    CHECK(loaded.steps_in_frame_loop);
    CHECK(loaded.machine_ticks == log.machine_ticks);

    app::KeyLog own;  // the engine's own run has none of them
    REQUIRE(own.save(file.path.string()));
    REQUIRE(loaded.load(file.path.string()));
    CHECK(loaded.from_title.empty());
    CHECK_FALSE(loaded.steps_in_frame_loop);
    CHECK(loaded.machine_ticks.empty());
}

TEST_CASE("a replay counted in the frame loop gives keys only at its passes, and ends when they stop coming") {
    app::KeyLog log;
    log.steps_in_frame_loop = true;
    log.events.push_back({1, 0x27});
    app::ReplayKeys keys(log);
    std::vector<std::uint8_t> codes;
    CHECK(keys.poll(codes, true));  // step 0
    CHECK(keys.poll(codes, false));  // a life lost's page: no step
    CHECK(codes.empty());
    CHECK(keys.poll(codes, true));  // step 1
    CHECK(codes == std::vector<std::uint8_t>{0x27});
    bool more = true;
    for (int pass = 0; pass < 3000 && more; ++pass) more = keys.poll(codes, false);
    CHECK_FALSE(more);
}
