// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <optional>
#include <vector>

#include "app/save_file.hpp"
#include "doctest.h"

namespace {

constexpr std::size_t kCard = 4 * 0x10000, kMap = 0x10000;

// A save with something of every kind in it: long nothings, rows that repeat, and bytes with no pattern.
app::SaveData some_save() {
    app::SaveData d;
    d.level = 5;
    d.entered = 4;
    d.state.player_x = 0x1234;
    d.state.timer_ticks = 777;
    d.state.records.set_w(0x27d8, 0x0302);
    d.wall_cells.push_back({0x1020, 3, 2, {1, 2, 3, 4, 5, 6}});
    d.wall_cells.push_back({0x4000, 1, 1, {9}});
    d.palette_now.assign(48, 0x2a);
    d.card.assign(kCard, 0);
    std::uint32_t noise = 12345;
    for (std::size_t i = 0x4000; i < 0x8000; ++i) d.card[i] = static_cast<std::uint8_t>(i % 40);  // rows that repeat
    for (std::size_t i = 0x20000; i < 0x21000; ++i) {
        noise = noise * 1664525u + 1013904223u;
        d.card[i] = static_cast<std::uint8_t>(noise >> 24);
    }
    d.cells[7].tile = 0x42;
    d.cells[7].drawn = true;
    d.status.lives = 3;
    d.status.score = 123456;
    d.map.assign(kMap, 0);
    d.map[0x1234] = 0x77;
    d.variant = 1;
    return d;
}

bool same(const app::SaveData& a, const app::SaveData& b) {
    if (a.level != b.level || a.entered != b.entered || a.variant != b.variant || a.palette_now != b.palette_now || a.card != b.card || a.map != b.map) return false;
    if (a.state.player_x != b.state.player_x || a.state.timer_ticks != b.state.timer_ticks || a.state.records.w(0x27d8) != b.state.records.w(0x27d8)) return false;
    if (a.wall_cells.size() != b.wall_cells.size()) return false;
    for (std::size_t i = 0; i < a.wall_cells.size(); ++i) {
        if (a.wall_cells[i].at != b.wall_cells[i].at || a.wall_cells[i].width != b.wall_cells[i].width || a.wall_cells[i].rows != b.wall_cells[i].rows || a.wall_cells[i].cells != b.wall_cells[i].cells) return false;
    }
    return a.cells[7].tile == b.cells[7].tile && a.cells[7].drawn == b.cells[7].drawn && a.status.lives == b.status.lives && a.status.score == b.status.score;
}

}  // namespace

TEST_CASE("save file: what's written reads back the same, and is far smaller than what it holds") {
    const app::SaveData saved = some_save();
    const std::vector<std::uint8_t> bytes = app::save_bytes(saved);
    const std::optional<app::SaveData> back = app::save_from(bytes);
    REQUIRE(back.has_value());
    CHECK(same(saved, *back));
    CHECK(bytes.size() < 40000);  // of some 400,000
}

TEST_CASE("save file: an empty one reads back, with its lists empty") {
    app::SaveData saved;
    saved.card.assign(kCard, 0);
    saved.map.assign(kMap, 0);
    const std::optional<app::SaveData> back = app::save_from(app::save_bytes(saved));
    REQUIRE(back.has_value());
    CHECK(back->wall_cells.empty());
    CHECK(back->palette_now.empty());
}

TEST_CASE("save file: cut short anywhere it's refused, and with a byte changed it's refused or says the same") {
    const std::vector<std::uint8_t> bytes = app::save_bytes(some_save());
    for (const std::size_t keep : {std::size_t{0}, std::size_t{3}, std::size_t{15}, std::size_t{16}, std::size_t{17}, bytes.size() / 2, bytes.size() - 1}) {
        CHECK_FALSE(app::save_from(std::vector<std::uint8_t>(bytes.begin(), bytes.begin() + static_cast<std::ptrdiff_t>(keep))).has_value());
    }
    for (const std::size_t at : {std::size_t{0}, std::size_t{4}, std::size_t{9}, std::size_t{13}, std::size_t{16}, std::size_t{200}, bytes.size() / 2, bytes.size() - 1}) {
        std::vector<std::uint8_t> changed = bytes;
        changed[at] ^= 0x55;
        // Refused, or the very same save: the sum is of what it unpacks to.
        const std::optional<app::SaveData> read = app::save_from(changed);
        CHECK((!read.has_value() || same(some_save(), *read)));
    }
    std::vector<std::uint8_t> longer = bytes;
    longer.push_back(0);
    CHECK_FALSE(app::save_from(longer).has_value());
}

TEST_CASE("save file: bytes that aren't one are refused, whatever they are") {
    CHECK_FALSE(app::save_from({}).has_value());
    CHECK_FALSE(app::save_from({'n', 'o', 't', ' ', 'a', ' ', 's', 'a', 'v', 'e'}).has_value());
    std::vector<std::uint8_t> noise(5000);
    std::uint32_t n = 99;
    for (std::uint8_t& byte : noise) {
        n = n * 1664525u + 1013904223u;
        byte = static_cast<std::uint8_t>(n >> 24);
    }
    CHECK_FALSE(app::save_from(noise).has_value());
    // The right head, then something that isn't what it says follows.
    std::vector<std::uint8_t> bad = app::save_bytes(some_save());
    bad.resize(16);
    bad.insert(bad.end(), {0x85, 0x10, 0x00});
    CHECK_FALSE(app::save_from(bad).has_value());
    // And a head that says more is to come than a save could be.
    std::vector<std::uint8_t> huge = app::save_bytes(some_save());
    huge[8] = huge[9] = huge[10] = huge[11] = 0xff;
    CHECK_FALSE(app::save_from(huge).has_value());
}

TEST_CASE("save file: a card or a map of another size isn't a save") {
    app::SaveData d = some_save();
    d.card.resize(100);
    CHECK_FALSE(app::save_from(app::save_bytes(d)).has_value());
    d = some_save();
    d.map.resize(100);
    CHECK_FALSE(app::save_from(app::save_bytes(d)).has_value());
    d = some_save();
    d.level = 40;
    CHECK_FALSE(app::save_from(app::save_bytes(d)).has_value());
}

TEST_CASE("save file: one that's there but can't be read is told from none") {
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "laetoli_save_on_disk";
    std::filesystem::remove_all(dir);
    std::filesystem::create_directories(dir);
    const std::string path = (dir / "game.sav").string();
    CHECK(app::save_on_disk(path) == app::SaveOnDisk::None);
    REQUIRE(app::write_save(path, some_save()));
    CHECK(app::save_on_disk(path) == app::SaveOnDisk::Readable);
    std::vector<std::uint8_t> other = app::save_bytes(some_save());
    other[4] ^= 0xff;  // the version, after the magic
    std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(other.data()), static_cast<std::streamsize>(other.size()));  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): bytes to a stream
    CHECK(app::save_on_disk(path) == app::SaveOnDisk::Unreadable);
    std::filesystem::remove_all(dir);
}
