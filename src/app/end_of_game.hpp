// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "core/game_files.hpp"
#include "core/planar.hpp"
#include "core/program_data.hpp"
#include "core/state.hpp"
#include "core/video.hpp"
#include "systems/end_screens.hpp"

namespace app {

// The ways a game ends before the title comes back: CASTLE, THEEND and its picture, and GAMEOVER.
class EndOfGame {
public:
    EndOfGame(const core::GameFiles& files, core::Video& video, core::State& s) : files_(files), video_(video), s_(s) {}

    void begin_castle();
    void begin_the_end(int year);
    // cs:506c. The tables must outlast it, as a level's own do.
    void begin_game_over(const core::ProgramData& tables);

    bool active() const { return picture_ != nullptr || game_over_ != nullptr || big_ != nullptr; }
    // The next page. False when it's over, and the title's next.
    bool step();
    bool shows_picture() const { return picture_ != nullptr; }
    core::IndexedFrame page() const { return picture_->page(); }
    const systems::BigPicture* big_picture() const { return big_.get(); }
    // Game over, while it's what the page shows.
    const systems::GameOverScreen* game_over() const { return picture_ == nullptr && big_ == nullptr ? game_over_.get() : nullptr; }
    const std::vector<std::uint8_t>& palette() const;
    double page_seconds() const;
    // A place in the music list to start now, once.
    int take_music();

private:
    bool step_big();
    void show_big();

    const core::GameFiles& files_;
    core::Video& video_;
    core::State& s_;
    std::unique_ptr<systems::PictureScreen> picture_;
    std::unique_ptr<systems::GameOverScreen> game_over_;
    std::unique_ptr<systems::BigPicture> big_;
    bool big_key_down_ = false;
    bool game_over_after_big_ = false;
    const core::ProgramData* tables_ = nullptr;
    bool big_after_picture_ = false;
    int music_ = -1;
};

}  // namespace app
