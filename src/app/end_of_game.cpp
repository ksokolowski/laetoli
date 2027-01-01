// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "app/end_of_game.hpp"

#include "core/timer.hpp"
#include "systems/demo.hpp"
#include "systems/map_screen.hpp"

namespace app {
namespace {

constexpr int kAllColours = 0xff, kEndColours = 0x10;
constexpr int kEndPictureFrom = 0x7ca;
constexpr int kGameOverMusic = 0x11;
constexpr std::uint16_t kF4Key = 0x2832;

}  // namespace

void EndOfGame::begin_castle() { picture_ = std::make_unique<systems::PictureScreen>(files_.unpacked("CASTLE"), kAllColours, s_); }

void EndOfGame::begin_the_end(int year) {
    systems::clear_video_memory(video_);
    big_after_picture_ = year >= kEndPictureFrom;
    picture_ = std::make_unique<systems::PictureScreen>(files_.unpacked("THEEND"), kEndColours, s_);
}

void EndOfGame::show_big() { big_ = std::make_unique<systems::BigPicture>(systems::end_picture(files_)); }

// Ctrl+Alt+E shows the picture first, then BOULA and GAMEOVER.
void EndOfGame::begin_game_over(const core::ProgramData& tables) {
    tables_ = &tables;
    if (!game_over_after_big_ && systems::end_picture_keys_held(s_)) {
        show_big();
        game_over_after_big_ = true;
        return;
    }
    game_over_after_big_ = false;
    music_ = kGameOverMusic;
    game_over_ = std::make_unique<systems::GameOverScreen>(s_, tables, files_, video_);
}

// cs:0bbe's wait, on the picture.
bool EndOfGame::step_big() {
    systems::read_input(s_);
    core::advance_timer(s_, 1);
    const bool held = s_.input_fire != 0 || s_.records.b(kF4Key) != 0;
    big_key_down_ = big_key_down_ || held;
    if (held || !big_key_down_) return true;
    big_ = nullptr;
    big_key_down_ = false;
    if (!game_over_after_big_) return false;
    begin_game_over(*tables_);
    return true;
}

bool EndOfGame::step() {
    if (big_ != nullptr) return step_big();
    if (picture_ != nullptr) {
        if (picture_->step()) return true;
        picture_ = nullptr;
        if (!big_after_picture_) return false;
        big_after_picture_ = false;
        show_big();
        return true;
    }
    if (game_over_->step()) return true;
    game_over_ = nullptr;
    systems::reset_for_a_new_game(s_);
    return false;
}

const std::vector<std::uint8_t>& EndOfGame::palette() const {
    if (picture_ != nullptr) return picture_->palette();
    if (game_over_ != nullptr) return game_over_->palette();
    return big_->palette;
}

double EndOfGame::page_seconds() const {
    if (picture_ != nullptr) return picture_->page_seconds();
    if (game_over_ != nullptr) return game_over_->page_seconds();
    return core::ticks_to_seconds(1);
}

int EndOfGame::take_music() {
    const int place = music_;
    music_ = -1;
    return place;
}

}  // namespace app
