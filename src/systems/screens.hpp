// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <vector>

#include "core/game_files.hpp"
#include "core/program_data.hpp"
#include "core/state.hpp"
#include "core/video.hpp"

namespace systems {

// The screens before a level, from cs:912b to cs:8f2d. A step is one wait for the retrace, one flip, or a tick of the title's wait.
class MotifScreen;

class TitleSequence {
public:
    enum class Step { Running, Demo, Game };

    // code_of gives a level's code, as the machine's own: cs:932f.
    TitleSequence(const core::GameFiles& files, const core::ProgramData& data, core::State& s, core::Video& video, std::function<std::uint16_t(int)> code_of, bool from_the_start = true);
    ~TitleSequence();

    Step step();
    bool chunky() const { return picture_ != nullptr; }  // picture() holds a byte a pixel
    bool mode_13h() const { return chunky() && phase_ != Phase::Motif && phase_ != Phase::MotifOut; }  // or it's MOTIF's planes, drawn out for the window
    int chosen_level() const;
    // For the gate: where keys are read next, so it can give the original's. A title's wait only looks.
    bool reads_keys() const;
    bool at_title_wait() const { return phase_ == Phase::MenuWait && next_frame_ >= frames_.size(); }
    bool expert() const;
    const std::vector<std::uint8_t>& picture() const { return *picture_; }
    const std::vector<std::uint8_t>& palette() const { return shown_colours_; }
    // While a fade is shown, the colours whole it goes from or to: the same picture in each of its steps' colours, so a picture
    // made in these can be drawn again in the step's. Null when none is.
    const std::vector<std::uint8_t>* fade_colours() const { return fade_colours_.get(); }
    double page_seconds() const { return page_seconds_; }
    // For the gate: whether this step was a place it records, and what the card's start held there.
    bool recorded() const { return recorded_; }
    bool nothing_yet() const { return nothing_yet_; }
    std::uint16_t card_start() const { return card_start_; }
    // The choice or password screen, while it's what picture() shows.
    // The walk before the demo, cs:8f2d: each page is walk_back() with sprites drawn over it, and those are kept in the video's scene.
    bool walking() const { return phase_ == Phase::WalkIn || phase_ == Phase::WalkOut; }
    core::IndexedFrame walk_back() const;
    const MotifScreen* motif_shown() const { return phase_ == Phase::Motif || phase_ == Phase::MotifOut ? motif_.get() : nullptr; }
    // A place in the music list to start now, once.
    int take_music() {
        const int place = music_cue_;
        music_cue_ = -1;
        return place;
    }

private:
    enum class Phase { Present, Menu, MenuWait, MenuOut, Menu2, WalkIn, WalkOut, Over, Motif, MotifOut };
    struct Frame {
        const std::vector<std::uint8_t>* picture;
        std::vector<std::uint8_t> colours;
        bool nothing_yet;
        std::shared_ptr<const std::vector<std::uint8_t>> fade_colours;
    };

    void retrace(const std::vector<std::uint8_t>* picture, bool nothing_yet = false);
    void show_256(const std::vector<std::uint8_t>& file, int colours);
    void fade_in(const std::vector<std::uint8_t>* picture, const std::uint8_t* target);
    void fade_out(const std::vector<std::uint8_t>* picture);
    void fade_present(const std::uint8_t* target);
    void begin_present();
    void begin_menu2();
    void begin_walk();
    void begin_walk_out();
    Step next_phase();
    Step step_menu_wait();
    void step_walk_in();
    void step_walk_out();
    void next_frame_of(std::uint16_t slot);
    void draw_walk();
    void pass_time(double seconds);
    void begin_motif(bool password);
    void step_motif();

    const core::GameFiles& files_;
    core::ProgramData data_;
    core::State& s_;
    core::Video& video_;
    Phase phase_ = Phase::Present;
    const std::vector<std::uint8_t>* picture_ = nullptr;
    std::vector<std::vector<std::uint8_t>> pictures_;
    std::vector<std::uint8_t> dac_;
    std::vector<std::uint8_t> shown_colours_;
    std::shared_ptr<const std::vector<std::uint8_t>> fading_;       // the fade being written to frames_
    std::shared_ptr<const std::vector<std::uint8_t>> fade_colours_;  // the one shown
    std::vector<Frame> frames_;
    std::vector<std::uint8_t> blank_;
    std::size_t next_frame_ = 0;
    int colours_ = 0;
    int music_cue_ = -1;
    int walk_steps_ = 0;
    double page_seconds_ = 0.0;
    double owed_ticks_ = 0.0;
    bool recorded_ = false;
    bool nothing_yet_ = false;
    std::uint16_t card_start_ = 0;
    std::function<std::uint16_t(int)> code_of_;
    std::unique_ptr<MotifScreen> motif_;
};

}  // namespace systems
