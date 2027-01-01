// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "app/save_file.hpp"
#include "app/end_of_game.hpp"
#include "app/game_menu.hpp"
#include "systems/year_screen.hpp"
#include "app/level_run.hpp"
#include "core/game_files.hpp"
#include "core/planar.hpp"
#include "core/state.hpp"
#include "core/video.hpp"
#include "systems/level.hpp"
#include "systems/map_screen.hpp"
#include "systems/screens.hpp"

namespace app {

// What the title hands the demo: where it's got to in the recording, and the rest as measured.
systems::FromTitle demo_title();
// What the title hands a played game, as measured.
systems::FromTitle played_title();

// A game in play: what's drawing the next page, in the shape of Olduvai's sequencer. It holds the level, as play moves between them.
class Session {
public:
    Session(const core::GameFiles& files, core::Video& video, systems::MachineCode machine, systems::Level level, core::State state)
        : files_(files), video_(video), machine_(machine), level_(std::make_unique<systems::Level>(std::move(level))), s_(std::move(state)) {
        s_.music_wanted = [this](std::uint8_t place) {
            if (place != playing_) music(place, true);
        };
    }

    // The next page. False when what follows isn't written, or the player's left.
    bool next_page();
    // The machine's ticks for each warp's fades and life lost's restart, in turn, as a replay of the original's run has them.
    void feed_machine_ticks(std::vector<std::uint16_t> ticks) { machine_ticks_ = std::move(ticks); }
    void say_where_it_stopped(int frame) const;
    std::string title_when_stopped() const;
    // The window's: the level and its name in a game, "Laetoli" alone on the title and in its demo.
    std::string window_title() const;
    bool in_ending() const { return run_.in_ending(); }
    // A pass of the level's frame loop, cs:0214's, as the original counts them: a level shown, and no life being lost, summary or wipe.
    bool in_frame_loop() const { return level_ != nullptr && shows_a_level() && run_.idle(); }
    std::uint16_t stopped_at() const { return s_.stopped_at; }
    // The page on show, as gate 2 compares it: its planes in turn, without the row the game never draws.
    void add_page_to(std::vector<std::uint8_t>& out) const;
    core::IndexedFrame page() const;
    // LEVELH and LEVELI's picture while it's up: mode 12h's, too big for a page.
    const systems::BigPicture* big_picture() const { return end_.big_picture(); }
    const std::vector<std::uint8_t>& palette() const { return end_.active() ? end_.palette() : year_wait_.active() ? year_wait_.colours() : title_ != nullptr ? title_->palette() : map_ != nullptr ? map_->palette() : !s_.palette_now.empty() ? s_.palette_now : level_->palette(); }
    // While the title's screens fade, the colours whole the fade goes from or to (TitleSequence::fade_colours); null otherwise.
    const std::vector<std::uint8_t>* fade_colours() const { return !end_.active() && !year_wait_.active() && title_ != nullptr ? title_->fade_colours() : nullptr; }
    // A level's colours on their way to dark or back, a step a page (cs:6772): where they set out from, where they're going, and the
    // steps taken. Nothing when they're still.
    struct ColourMove {
        std::vector<std::uint8_t> from;
        std::vector<std::uint8_t> to;
        int step = 0;
    };
    std::optional<ColourMove> colour_move() const;
    // How long this page stays up, given what the timer read before it: what the timer's moved, or what its own wait is.
    double page_seconds(std::uint16_t ticks_before) const;
    core::State& state() { return s_; }
    const core::State& state() const { return s_; }
    const core::State& state_for_report() const { return s_; }
    const core::Video& video() const { return video_; }
    const core::Cheats& cheats() const { return s_.cheat; }
    core::ProgramData data() const { return level_->data(); }
    const systems::Level& level() const { return *level_; }
    int level_index() const { return s_.records.b(core::place::kLevelNumber); }
    // The level last gone on to, or -1 if it's still the first.
    int entered_level() const { return entered_level_; }
    bool in_map() const { return map_ != nullptr; }
    // The map, when it's what page() shows.
    const systems::MapScreen* map_shown() const { return end_.shows_picture() || (title_ != nullptr && title_->chunky()) ? nullptr : map_.get(); }
    // The close-in's circle, while a level's end is closing in on the player.
    std::optional<systems::LevelEnd::Circle> closing() const { return shows_a_level() && run_.ending() != nullptr ? run_.ending()->closing() : std::nullopt; }
    // Game over, when it's what page() shows.
    const systems::TitleSequence* walk_shown() const { return end_.shows_picture() || title_ == nullptr || !title_->walking() ? nullptr : title_.get(); }
    const systems::GameOverScreen* game_over_shown() const { return end_.game_over(); }
    // The choice or password screen, when it's what page() shows.
    const systems::MotifScreen* motif_shown() const { return end_.shows_picture() || title_ == nullptr || !title_->chunky() ? nullptr : title_->motif_shown(); }
    // Whether the page showing is a level's, which has a scene, rather than a screen's.
    bool shows_a_level() const { return title_ == nullptr && map_ == nullptr && !end_.active() && !year_wait_.active(); }
    // What the menu key can offer here.
    MenuPlace menu_place() const;
    const std::vector<std::uint8_t>& fonts() const { return video_.fonts; }
    // From a level, by the menu: back to the title, as the game's own ends go.
    void leave_to_title();
    // A cheat: straight to the level so many along, wrapping round, keeping score and lives.
    void change_level_by(int by);
    // A dev aid: the level begun again with the player at a place, as a lost life begins it at its checkpoint. False off a level.
    bool begin_at(std::uint16_t x, std::uint16_t y);
    // The level as it is this page, kept to come back to: the state, what's on the card, and the level's map as play has changed
    // it. Only in plain play: not in a demo, a death, a summary or a screen. False if it can't be now, or there's nothing kept.
    enum class Kept_ { No, ForNow, ToFile };
    Kept_ keep();
    bool go_back();
    // A file to go back to that this version can't read: another version's, or damaged.
    bool save_unreadable() const { return !save_file_.empty() && save_on_disk(save_file_) == SaveOnDisk::Unreadable; }
    // Where a kept level is also written, and read from when none's been kept this run. Empty for nowhere, as a replay has it:
    // its pages are its keys' alone.
    void set_save_file(std::string path) { save_file_ = std::move(path); }
    // Straight to a level, keeping score and lives. Its own number starts it again.
    void go_to_level(int index);
    // From the title's menu, or over the demo: what the title's own keys do, to a level of its choosing.
    void start_game(int level, bool expert);
    // From the program's start, rather than a level's.
    void start_at_title(int year = 0);
    const systems::TitleSequence* title() const { return title_.get(); }
    // Where music starts: cs:02cc's calls that are written so far.
    void set_music_out(std::function<void(int place, const std::vector<std::uint8_t>& module, bool in_demo)> out) { music_out_ = std::move(out); }
    // cs:01ab's: the level's music. In the demo cs:02ed starts nothing, so the title's goes on; a demo begun by itself has it to go on.
    void start_music() {
        if (s_.demo_mode == 1) {
            if (playing_ < 0) music(kTitleMusic, false);
            return;
        }
        music(level_->data().byte(static_cast<std::uint16_t>(kLevelMusic + s_.records.b(core::place::kLevelNumber))), true);
    }

private:
    static constexpr int kPeriodYear = 1995;
    static constexpr int kTitleMusic = 3;  // the title's, still playing when the demo starts
    static constexpr int kMapMusic = 2;
    static constexpr std::uint16_t kLevelMusic = 0x2d20;

    void music(int place, bool demo_stops_it);
    bool map_page();
    bool leave_level();
    bool title_page();
    void begin_from_title();
    bool end_page();
    void play_end_music();
    void back_to_title();
    void make_title(bool from_the_start) {
        title_ = std::make_unique<systems::TitleSequence>(files_, title_data_(), s_, video_, [this](int level) { return systems::level_code(machine_, level); }, from_the_start);
        played_from_title_ = true;
    }
    bool step_page();
    void begin_level_after_map();
    core::ProgramData title_data_() const { return level_->data(); }
    bool next_level();
    bool enter_level(int next);

    const core::GameFiles& files_;
    core::Video& video_;
    systems::MachineCode machine_;
    std::unique_ptr<systems::Level> level_;
    core::State s_;
    EndOfGame end_{files_, video_, s_};
    LevelRun run_{s_};
    std::unique_ptr<systems::MapScreen> map_;
    int playing_ = -1;  // cs:02cc does nothing for the music already playing
    double map_seconds_ = 0.0;
    int entered_level_ = -1;
    std::unique_ptr<systems::TitleSequence> title_;
    int year_ = kPeriodYear;
    systems::YearWait year_wait_;
    bool leaving_title_ = false;
    bool clock_replaced_ = false;
    bool played_from_title_ = false;
    // What the title chose, for when the map's over.
    struct Chosen {
        int level = 0;
        bool expert = false;
        bool demo = false;
    };
    Chosen chosen_;
    std::function<void(int, const std::vector<std::uint8_t>&, bool)> music_out_;
    struct Kept {
        core::State s;
        core::Video video;
        systems::Level level;
        int entered = -1;
    };
    std::unique_ptr<Kept> kept_;
    std::vector<std::uint16_t> machine_ticks_;
    std::size_t machine_ticks_used_ = 0;
    bool step_page_with_machine_ticks();
    std::string save_file_;
    bool in_plain_play() const;
    SaveData save_data() const;
    bool load_data(const SaveData& data);
};

}  // namespace app
