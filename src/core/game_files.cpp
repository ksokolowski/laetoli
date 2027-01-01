// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "core/game_files.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>

#include "core/program_layout.hpp"
#include "core/sha256.hpp"

namespace core {
namespace {

constexpr std::array<const char*, 40> kPacked = {
    "ALLFONTS", "BACK0",  "BACK1",  "BACK2",  "BACK3",  "BACK4",  "BACK5",  "CASTLE", "FRONT",   "GAMEOVER",
    "KEYB",     "LEVEL1", "LEVEL2", "LEVEL3", "LEVEL4", "LEVEL5", "LEVEL6", "LEVEL7", "LEVEL8",  "LEVEL9",
    "LEVELA",   "LEVELB", "LEVELC", "LEVELD", "LEVELE", "LEVELF", "LEVELG", "LEVELH", "LEVELI",  "MAP",
    "MENU",     "MENU2",  "MOTIF",  "PRE2",   "PRESENT", "SAMPLE", "SPRITES", "THEEND", "TITUS", "UNION"};
constexpr std::array<const char*, 12> kMusic = {"BOULA", "BRAVO", "CARTE", "CODE", "FINAL", "GLACE", "KOOL", "MINES", "MONSTER", "MYSTERY", "PRES", "PRESENTA"};
constexpr const char* kProgram = "PRE2";
// The builds of the program known, by the start of their files' SHA-256.
constexpr const char* kGog = "c9be809bafde6c22";
constexpr const char* kCd1995 = "d319baac69ca8de2";

std::optional<formats::Bytes> read_file(const std::string& dir, const std::string& file) {
    std::ifstream f(path_in(dir, file), std::ios::binary);
    if (!f) return std::nullopt;
    return formats::Bytes{std::istreambuf_iterator<char>(f), {}};
}

bool same_but_for_case(const std::string& a, const std::string& b) {
    const auto upper = [](char c) { return std::toupper(static_cast<unsigned char>(c)); };
    return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [&](char x, char y) { return upper(x) == upper(y); });
}

bool is_build(const formats::Bytes& packed, const char* sum) { return sha256_hex(packed.data(), packed.size()).rfind(sum, 0) == 0; }
bool known_build(const formats::Bytes& packed) { return is_build(packed, kGog) || is_build(packed, kCd1995); }

// A file unpacked, the program as GOG's release has it.
formats::Bytes unpack_file(const std::string& name, const formats::Bytes& packed) {
    if (name == kProgram && is_build(packed, kCd1995)) return in_gog_layout(formats::unpack(packed));
    return formats::unpack(packed);
}

}  // namespace

std::string path_in(const std::string& dir, const std::string& name) {
    namespace fs = std::filesystem;
    const fs::path as_named = fs::path(dir) / name;
    std::error_code error;
    if (fs::exists(as_named, error)) return as_named.string();
    for (const fs::directory_entry& entry : fs::directory_iterator(dir, error)) {
        if (same_but_for_case(entry.path().filename().string(), name)) return entry.path().string();
    }
    return as_named.string();
}

std::variant<GameFiles, OpenError> GameFiles::open(const std::string& dir) {
    GameFiles files;
    for (const char* name : kMusic) {
        const std::string file = std::string(name) + ".TRK";
        const auto packed = read_file(dir, file);
        if (!packed) return OpenError{file, "can't be read"};
        try {
            files.unpacked_[file] = formats::unpack(*packed);
        } catch (const formats::BadFile& e) {
            return OpenError{file, std::string("can't be decoded: ") + e.what()};
        }
    }
    for (const char* name : kPacked) {
        const std::string file = std::string(name) + ".SQZ";
        const auto packed = read_file(dir, file);
        if (!packed) return OpenError{file, "can't be read"};
        if (name == std::string(kProgram) && !known_build(*packed)) return OpenError{file, "this build of the game isn't supported yet"};
        try {
            files.unpacked_[name] = unpack_file(name, *packed);
            if (name == std::string("TITUS")) files.unpacked_["TITUS as packed"] = *packed;
        } catch (const formats::BadFile& e) {
            return OpenError{file, std::string("can't be decoded: ") + e.what()};
        }
    }
    return files;
}

}  // namespace core
