// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
// On the player's files, from LAETOLI_GAME_DATA. Exits 77 without them, and a skip fails the gate where they are.
#define DOCTEST_CONFIG_IMPLEMENT
#include <array>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <utility>
#include <variant>

#include "core/game_files.hpp"
#include "doctest.h"

namespace fs = std::filesystem;

namespace {

const char* game_dir() { return std::getenv("LAETOLI_GAME_DATA"); }

constexpr std::array<std::pair<const char*, std::size_t>, 40> kUnpackedSizes = {{
    {"ALLFONTS", 10528}, {"BACK0", 32000},   {"BACK1", 32000},   {"BACK2", 32000},   {"BACK3", 32000},
    {"BACK4", 32000},    {"BACK5", 32000},   {"CASTLE", 66304},  {"FRONT", 20864},   {"GAMEOVER", 32000},
    {"KEYB", 2048},      {"LEVEL1", 21797},  {"LEVEL2", 43429},  {"LEVEL3", 31909},  {"LEVEL4", 41637},
    {"LEVEL5", 61733},   {"LEVEL6", 60453},  {"LEVEL7", 42661},  {"LEVEL8", 58789},  {"LEVEL9", 56101},
    {"LEVELA", 33829},   {"LEVELB", 12453},  {"LEVELC", 18981},  {"LEVELD", 18597},  {"LEVELE", 37797},
    {"LEVELF", 54565},   {"LEVELG", 27045},  {"LEVELH", 66400},  {"LEVELI", 66400},  {"MAP", 64000},
    {"MENU", 66304},     {"MENU2", 32048},   {"MOTIF", 32000},   {"PRE2", 87452},    {"PRESENT", 96128},
    {"SAMPLE", 60768},   {"SPRITES", 156984}, {"THEEND", 66304}, {"TITUS", 66304},   {"UNION", 69632},
}};

// A copy of the player's files that a test can damage.
class TempGame {
public:
    TempGame() {
        dir_ = fs::temp_directory_path() / ("laetoli_test_" + std::to_string(std::rand()));
        fs::create_directories(dir_);
        for (const auto& e : fs::directory_iterator(fs::path(game_dir()))) fs::copy_file(e.path(), dir_ / e.path().filename());
    }
    TempGame(const TempGame&) = delete;
    TempGame& operator=(const TempGame&) = delete;
    ~TempGame() {
        std::error_code ignored;
        fs::remove_all(dir_, ignored);
    }
    fs::path path(const std::string& name) const { return dir_ / name; }
    const fs::path& dir() const { return dir_; }

private:
    fs::path dir_;
};

core::OpenError open_error(const fs::path& dir) {
    auto opened = core::GameFiles::open(dir.string());
    REQUIRE(std::holds_alternative<core::OpenError>(opened));
    return std::get<core::OpenError>(opened);
}

}  // namespace

TEST_CASE("the player's files open, and unpack to their exact sizes") {
    auto opened = core::GameFiles::open(game_dir());
    REQUIRE(std::holds_alternative<core::GameFiles>(opened));
    const auto& files = std::get<core::GameFiles>(opened);
    for (const auto& expected : kUnpackedSizes) {
        CAPTURE(expected.first);
        CHECK(files.unpacked(expected.first).size() == expected.second);
    }
}

TEST_CASE("another build of the program is refused, naming the file") {
    TempGame game;
    {
        std::fstream f(game.path("PRE2.SQZ"), std::ios::binary | std::ios::in | std::ios::out);
        f.seekp(100);
        f.put('\x5a');
    }
    const auto error = open_error(game.dir());
    CHECK(error.file == "PRE2.SQZ");
    CHECK(error.reason.find("isn't supported") != std::string::npos);
}

TEST_CASE("a damaged file gives an error naming it") {
    TempGame game;
    fs::resize_file(game.path("LEVEL1.SQZ"), fs::file_size(game.path("LEVEL1.SQZ")) / 2);
    CHECK(open_error(game.dir()).file == "LEVEL1.SQZ");
    fs::resize_file(game.path("LEVEL1.SQZ"), 0);
    CHECK(open_error(game.dir()).file == "LEVEL1.SQZ");
}

TEST_CASE("a missing file gives an error naming it") {
    TempGame game;
    fs::remove(game.path("LEVEL1.SQZ"));
    CHECK(open_error(game.dir()).file == "LEVEL1.SQZ");
    fs::remove(game.path("KOOL.TRK"));
    CHECK(!open_error(game.dir()).file.empty());
}

TEST_CASE("a directory that doesn't exist is an error, not a crash") {
    CHECK(!open_error("/nonexistent/laetoli").file.empty());
}

int main(int argc, char** argv) {
    if (game_dir() == nullptr || !fs::exists(fs::path(game_dir()) / "PRE2.SQZ")) return 77;
    return doctest::Context(argc, argv).run();
}
