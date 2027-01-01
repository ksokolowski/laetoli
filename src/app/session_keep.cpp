// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "app/session.hpp"

#include <algorithm>
#include <cstdio>
#include <memory>
#include <vector>

#include "systems/draw_frame.hpp"

namespace app {

bool Session::in_plain_play() const { return level_ != nullptr && shows_a_level() && run_.idle() && s_.demo_mode == 0 && s_.dying == 0 && s_.demo_over == 0; }

namespace {

// Each byte as its difference from another's: nothing where they're the same, which packs to next to nothing.
void differ(std::vector<std::uint8_t>& bytes, const std::uint8_t* from) {
    for (std::size_t i = 0; i < bytes.size(); ++i) bytes[i] ^= from[i];
}

}  // namespace

// The card and the map go in as their differences from the level as its files give it, read onto an empty card: most of the card
// is the level's own tiles, and most of the map is as it was.
SaveData Session::save_data() const {
    SaveData d;
    d.level = level_->index();
    d.entered = entered_level_;
    d.state = s_;
    d.wall_cells = s_.wall_cells;
    d.palette_now = s_.palette_now;
    d.card.assign(video_.vram.data(), video_.vram.data() + static_cast<std::size_t>(core::Planar::kPlanes) * core::Planar::kPlaneBytes);
    d.cells = video_.scene.cells;
    d.status = video_.scene.status;
    d.map = level_->map_bytes();
    d.variant = level_->variant();
    const auto empty = std::make_unique<core::Video>();
    const systems::Level as_read = systems::Level::load(files_, d.level, *empty);
    differ(d.card, empty->vram.data());
    differ(d.map, as_read.map_bytes().data());
    return d;
}

Session::Kept_ Session::keep() {
    if (!in_plain_play()) return Kept_::No;
    kept_ = std::make_unique<Kept>(Kept{s_, video_, *level_, entered_level_});
    if (save_file_.empty()) return Kept_::ForNow;
    if (write_save(save_file_, save_data())) return Kept_::ToFile;
    std::fprintf(stderr, "save: %s couldn't be written, so it's kept until the game closes\n", save_file_.c_str());
    return Kept_::ForNow;
}

// The level read again from the game's files, then made what the save says it was. Who's listening stays as it is now.
bool Session::load_data(const SaveData& d) {
    constexpr std::size_t kCardBytes = static_cast<std::size_t>(core::Planar::kPlanes) * core::Planar::kPlaneBytes;
    if (!systems::Level::exists(d.level) || d.card.size() != kCardBytes) return false;
    auto card = std::make_unique<core::Video>();
    auto level = std::make_unique<systems::Level>(systems::Level::load(files_, d.level, *card));
    std::vector<std::uint8_t> map = d.map;
    if (map.size() != level->map_bytes().size()) return false;
    differ(map, level->map_bytes().data());
    level->set_map_bytes(map);
    level->set_variant(d.variant);
    level_ = std::move(level);
    for (std::size_t i = 0; i < kCardBytes; ++i) card->vram.data()[i] ^= d.card[i];
    video_ = *card;
    video_.scene = core::Scene{};
    video_.scene.cells = d.cells;
    video_.scene.status = d.status;
    static_cast<core::GameState&>(s_) = d.state;
    s_.wall_cells = d.wall_cells;
    s_.palette_now = d.palette_now;
    entered_level_ = d.entered;
    return true;
}

bool Session::begin_at(std::uint16_t x, std::uint16_t y) {
    constexpr std::uint16_t kCheckpoint = 0x6bad;
    if (!in_plain_play()) return false;
    s_.records.set_w(kCheckpoint, x);
    s_.records.set_w(kCheckpoint + 2, y);
    systems::restart_level(s_, level_->tables(), level_->map());
    systems::open_level_view(s_);
    clock_replaced_ = true;
    return true;
}

// From what was kept this run, or from the file. Everything is as it was kept, the cheats too.
bool Session::go_back() {
    const bool somewhere = title_ != nullptr || shows_a_level();
    if (!somewhere || year_wait_.active()) return false;
    const core::State now = s_;
    if (kept_ != nullptr) {
        level_ = std::make_unique<systems::Level>(kept_->level);
        video_ = kept_->video;
        s_ = kept_->s;
        entered_level_ = kept_->entered;
    } else {
        const std::optional<SaveData> saved = save_file_.empty() ? std::nullopt : read_save(save_file_);
        if (!saved || !load_data(*saved)) return false;
    }
    title_ = nullptr;
    leaving_title_ = false;
    map_ = nullptr;
    run_.clear();
    s_.show_page = now.show_page;
    s_.wait_for_keys = now.wait_for_keys;
    s_.sound_out = now.sound_out;
    s_.sound_toggle = now.sound_toggle;
    s_.music_wanted = now.music_wanted;
    s_.video = &video_;
    start_music();
    clock_replaced_ = true;  // the timer's the kept one, and its distance from this page's isn't a wait
    return true;
}

}  // namespace app
