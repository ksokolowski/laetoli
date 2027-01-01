// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
// The 1995 CD's copy of the game: its data, put where GOG's release has it, is GOG's. Each copy is checked where its files are,
// GOG's from LAETOLI_GAME_DATA and the CD's from LAETOLI_CD_DATA. Exits 77 without the CD's.
#define DOCTEST_CONFIG_IMPLEMENT
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <variant>

#include "core/game_files.hpp"
#include "core/program_layout.hpp"
#include "core/sha256.hpp"
#include "doctest.h"

namespace fs = std::filesystem;

namespace {

const char* cd_dir() { return std::getenv("LAETOLI_CD_DATA"); }

// The program's data less what the engine never reads: the card detection's, and the mixer's buffers, which SoundPlayer sets itself.
std::string data_sum(const core::GameFiles& files) {
    const formats::Bytes& program = files.unpacked("PRE2");
    REQUIRE(program.size() == core::kProgramBytes);
    formats::Bytes data(program.begin() + core::kDataSegmentInProgram, program.end());
    for (std::size_t at = 0xe4f; at < 0xe6f; ++at) data.at(at) = 0;
    for (std::size_t at = 0x10c1; at < 0x10c9; ++at) data.at(at) = 0;
    return core::sha256_hex(data.data(), data.size());
}

void check_copy(const std::string& dir) {
    const auto opened = core::GameFiles::open(dir);
    REQUIRE(std::holds_alternative<core::GameFiles>(opened));
    CHECK(data_sum(std::get<core::GameFiles>(opened)) == "37e9727ee50413db4fc866932eb572058133b237a080c345d97e2c621be26ac5");
}

}  // namespace

TEST_CASE("the CD's program becomes GOG's data") { check_copy(cd_dir()); }

TEST_CASE("the sum is GOG's own") {
    const char* gog = std::getenv("LAETOLI_GAME_DATA");
    if (gog != nullptr && fs::exists(fs::path(gog) / "PRE2.SQZ")) check_copy(gog);
}

TEST_CASE("the CD's program with a byte changed is refused, naming the file") {
    const fs::path dir = fs::temp_directory_path() / ("laetoli_cd_" + std::to_string(std::rand()));
    fs::create_directories(dir);
    for (const auto& e : fs::directory_iterator(fs::path(cd_dir()))) fs::copy_file(e.path(), dir / e.path().filename());
    {
        std::fstream f(dir / "PRE2.SQZ", std::ios::binary | std::ios::in | std::ios::out);
        f.seekp(100);
        f.put('\x5a');
    }
    const auto opened = core::GameFiles::open(dir.string());
    fs::remove_all(dir);
    REQUIRE(std::holds_alternative<core::OpenError>(opened));
    CHECK(std::get<core::OpenError>(opened).file == "PRE2.SQZ");
    CHECK(std::get<core::OpenError>(opened).reason.find("isn't supported") != std::string::npos);
}

TEST_CASE("a program of another size isn't converted") { CHECK_THROWS_AS(core::in_gog_layout(formats::Bytes(100)), formats::BadFile); }

int main(int argc, char** argv) {
    if (cd_dir() == nullptr || !fs::exists(fs::path(cd_dir()) / "PRE2.SQZ")) return 77;
    return doctest::Context(argc, argv).run();
}
