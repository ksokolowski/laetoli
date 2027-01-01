// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "app/session.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <utility>

#include "core/places.hpp"
#include "core/timer.hpp"
#include "systems/draw_frame.hpp"
#include "systems/frame.hpp"
#include "systems/level_rules.hpp"
#include "systems/demo.hpp"
#include "systems/sound_player.hpp"

namespace app {
namespace {

constexpr double kRetraceSeconds = 1.0 / 70.086;

// What outlasts a level's state, as it isn't the game's: who's listening, and the cheat.
struct Connections {
    std::function<void(double)> show_page;
    std::function<bool()> wait_for_keys;
    std::function<void(std::uint8_t)> sound_out;
    std::function<void()> sound_toggle;
    std::function<void(std::uint8_t)> music_wanted;
    core::Cheats cheat;
};

Connections connections_of(const core::State& s) { return {s.show_page, s.wait_for_keys, s.sound_out, s.sound_toggle, s.music_wanted, s.cheat}; }

void connect(core::State& s, const Connections& c) {
    s.show_page = c.show_page;
    s.wait_for_keys = c.wait_for_keys;
    s.sound_out = c.sound_out;
    s.sound_toggle = c.sound_toggle;
    s.music_wanted = c.music_wanted;
    s.cheat = c.cheat;
    s.cheat.blink_left = 0;
}

}  // namespace

systems::FromTitle demo_title() {
    systems::FromTitle title;
    title.variant = 1;
    title.weapon_reach = 0x14;
    title.clock_low = 0x248;  // its wait and its screens: the player's idle animation reads this
    title.timer_ticks = 0xde9;
    title.timer_phase = 1;
    title.demo_position = 6;
    title.demo_bits = 0x10;
    title.demo = true;
    return title;
}

systems::FromTitle played_title() {
    systems::FromTitle title;
    title.weapon_reach = 0x14;
    return title;
}

void Session::music(int place, bool demo_stops_it) {
    if (demo_stops_it && s_.demo_mode == 1) return;  // cs:02ed: what's playing goes on
    playing_ = place;
    if (!music_out_) return;
    const std::string name = systems::music_file_name(level_->data(), place);
    if (!name.empty()) music_out_(place, files_.unpacked(name), false);
}

// The screens, then the map, then the demo or the game.
void Session::start_at_title(int year) {
    if (year != 0) year_ = year;
    if (year < systems::kYearScreenFrom) {
        make_title(true);
        return;
    }
    s_.demo_mode = 0;
    year_wait_.begin(s_, level_->data(), video_, year);
}

// cs:012f, which every way back goes through. Its fade has shown already.
void Session::back_to_title() {
    systems::clear_video_memory(video_);
    systems::reset_for_the_title(s_);
    s_.demo_mode = 0;
    s_.demo_over = 0;
    s_.palette_now.clear();
    make_title(false);
    music(kTitleMusic, false);
}

MenuPlace Session::menu_place() const {
    if (title_ != nullptr || s_.demo_mode == 1) return MenuPlace::Title;
    if (year_wait_.active() || map_ != nullptr || end_.active() || run_.in_ending()) return MenuPlace::OnlyExit;
    return MenuPlace::Level;
}

void Session::leave_to_title() {
    run_.clear();
    back_to_title();
}

void Session::play_end_music() {
    const int place = end_.take_music();
    if (place >= 0) music(place, true);
}

bool Session::end_page() {
    if (end_.step()) {
        play_end_music();
        return true;
    }
    back_to_title();
    return true;
}

bool Session::title_page() {
    const systems::TitleSequence::Step step = title_->step();
    const int cue = title_->take_music();
    if (cue >= 0) music(cue, false);
    if (step == systems::TitleSequence::Step::Running) return true;
    if (step == systems::TitleSequence::Step::Game) {
        chosen_.level = title_->chosen_level();
        chosen_.expert = title_->expert();
        chosen_.demo = false;
        s_.demo_mode = 0;
    } else {
        chosen_.level = 0;
        chosen_.expert = false;
        chosen_.demo = true;
        s_.demo_mode = 1;
        s_.demo_position = 0;
        s_.demo_bits = 0;
        s_.demo_hold = 0;
    }
    title_ = nullptr;
    begin_from_title();
    return true;
}

void Session::begin_from_title() {
    if (!systems::rules_of_level(chosen_.level).has_map_before) {
        begin_level_after_map();
        return;
    }
    if (systems::has_castle_screen(chosen_.level, chosen_.expert ? 1 : 0)) {
        end_.begin_castle();
        return;
    }
    map_ = std::make_unique<systems::MapScreen>(s_, level_->data(), files_.unpacked("MAP"), video_, chosen_.level);
    leaving_title_ = true;
    music(kMapMusic, true);  // cs:9520
}

void Session::start_game(int level, bool expert) {
    chosen_.level = level;
    chosen_.expert = expert;
    chosen_.demo = false;
    s_.demo_mode = 0;
    s_.demo_over = 0;
    s_.stopped_at = 0;
    s_.palette_now.clear();
    title_ = nullptr;
    map_ = nullptr;
    run_.clear();
    begin_from_title();
}

void Session::begin_level_after_map() {
    leaving_title_ = false;
    map_ = nullptr;
    const Connections connections = connections_of(s_);
    systems::clear_video_memory(video_);
    level_ = std::make_unique<systems::Level>(systems::Level::load(files_, chosen_.level, video_));
    if (chosen_.expert) level_->set_variant(1);
    systems::FromTitle title = chosen_.demo ? demo_title() : played_title();
    title.variant = chosen_.expert ? 1 : (chosen_.demo ? title.variant : 0);
    s_ = systems::start_of_level(*level_, machine_, title, &video_);
    connect(s_, connections);
    start_music();
    systems::open_level_view(s_);
    clock_replaced_ = true;
}

// A page, with the next of the machine's ticks set for a warp or life lost it may end in: one that ran on more than a frame's
// timer used them (State::next_warp_ticks).
bool Session::step_page_with_machine_ticks() {
    const bool fed = machine_ticks_used_ < machine_ticks_.size();
    s_.next_warp_ticks = fed ? machine_ticks_[machine_ticks_used_] : 0;
    const std::uint16_t before = s_.timer_ticks;
    const bool more = step_page();
    if (fed && core::wrap16(s_.timer_ticks - before) > core::kTicksPerFrame) ++machine_ticks_used_;
    return more;
}

bool Session::next_page() {
    clock_replaced_ = false;
    if (step_page_with_machine_ticks()) return true;
    if (s_.stopped_at != 0x506c || s_.demo_mode != 1 || !played_from_title_) return false;
    // cs:506c, from the demo: back to the title. A played game's end comes with GAMEOVER's screen.
    map_ = nullptr;
    run_.clear();
    s_.demo_mode = 0;
    s_.demo_over = 0;
    s_.stopped_at = 0;
    s_.palette_now.clear();
    make_title(false);
    music(kTitleMusic, false);
    return true;
}

bool Session::step_page() {
    if (end_.active()) return end_page();
    if (year_wait_.active()) {
        if (!year_wait_.step(s_, level_->data(), video_)) make_title(true);
        return true;
    }
    if (title_ != nullptr) return title_page();
    if (map_ != nullptr) return map_page();
    const LevelRun::Next next = run_.step(*level_);
    const int place = run_.take_music();
    if (place >= 0) music(place, true);
    switch (next) {
        case LevelRun::Next::Page: return true;
        case LevelRun::Next::Leave: return leave_level();
        case LevelRun::Next::GameOver:
            end_.begin_game_over(level_->tables());
            play_end_music();
            return true;
        case LevelRun::Next::GameEnded:
            end_.begin_the_end(year_);
            return true;
        case LevelRun::Next::Stopped: return false;
    }
    return false;
}

bool Session::map_page() {
    if (map_->step()) {
        map_seconds_ += kRetraceSeconds;
        return true;
    }
    if (leaving_title_) {
        begin_level_after_map();
        return true;
    }
    return next_level();
}

// On from cs:0214's far side, to where ds:2d8a says: the map first, below level 11.
bool Session::leave_level() {
    const int next = s_.records.b(core::place::kLevelNumber);
    if (!systems::Level::exists(next)) {
        s_.stopped_at = 0x0163;
        return false;
    }
    if (systems::has_castle_screen(next, s_.records.b(core::place::kDifficulty))) {  // cs:0163: Beginner ends here
        end_.begin_castle();
        return true;
    }
    if (!systems::rules_of_level(next).has_map_before) return enter_level(next);
    map_ = std::make_unique<systems::MapScreen>(s_, level_->data(), files_.unpacked("MAP"), video_);
    music(kMapMusic, true);
    return true;
}

void Session::change_level_by(int by) {
    constexpr int kLevels = 16;
    go_to_level((level_index() + by + kLevels) % kLevels);
}

void Session::go_to_level(int index) {
    map_ = nullptr;
    run_.clear();
    enter_level(index);
}

bool Session::next_level() {
    map_ = nullptr;
    return enter_level(s_.records.b(core::place::kLevelNumber));
}

bool Session::enter_level(int next) {
    entered_level_ = next;
    const Connections connections = connections_of(s_);
    if (systems::rules_of_level(next).has_map_before) systems::clear_video_memory(video_);
    level_ = std::make_unique<systems::Level>(systems::Level::load(files_, next, video_));
    const int ticks = static_cast<int>((run_.take_seconds_spent() + map_seconds_) * core::kTicksPerSecond);
    map_seconds_ = 0.0;
    s_ = systems::next_level_state(*level_, s_, machine_, &video_, ticks);
    connect(s_, connections);
    start_music();
    systems::open_level_view(s_);
    clock_replaced_ = true;  // the summary's and the map's time is in the new timer, and isn't this page's to wait out
    return true;
}

void Session::say_where_it_stopped(int frame) const { std::fprintf(stderr, "frame %d: stopped at cs:%04x, not written yet\n", frame, s_.stopped_at); }

// Our names for the levels, in the order of their files.
constexpr std::array<const char*, 16> kLevelNames = {"Brown Rocks", "Grey Rocks", "Green Rocks", "Blue Forest", "Autumn Forest", "Inside the Tree", "Snow Slopes", "Ice Caves",
                                                     "Castle Halls", "Castle Keep", "Feast I", "Feast II", "Feast III", "Volcano Valley", "Congratulations", "Frozen Hollow"};

std::string Session::window_title() const {
    if (menu_place() == MenuPlace::Title) return "Laetoli";
    const int index = level_index();
    const auto at = static_cast<std::size_t>(index);
    const std::string name = at < kLevelNames.size() ? std::string(", ") + kLevelNames[at] : std::string();
    return "Laetoli: Level " + std::to_string(index + 1) + name + (cheats().spares() ? " (god mode)" : "");
}

std::string Session::title_when_stopped() const {
    std::array<char, 64> title{};
    std::snprintf(title.data(), title.size(), "Laetoli: stopped at cs:%04x, not written yet. Esc closes.", s_.stopped_at);
    return title.data();
}

void Session::add_page_to(std::vector<std::uint8_t>& out) const {
    constexpr int kDrawnBytes = 7960;
    for (int plane = 0; plane < core::Planar::kPlanes; ++plane) {
        for (int i = 0; i < kDrawnBytes; ++i) out.push_back(video_.vram.at(plane, static_cast<std::uint16_t>(s_.front_page + i)));
    }
}

core::IndexedFrame Session::page() const {
    if (end_.shows_picture()) return end_.page();
    if (title_ != nullptr && title_->chunky()) {
        core::IndexedFrame frame;
        std::copy(title_->picture().begin(), title_->picture().end(), frame.pixels.begin());
        return frame;
    }
    if (map_ != nullptr) return map_->page();
    return systems::frame_from(video_.vram, s_.front_page);
}

std::optional<Session::ColourMove> Session::colour_move() const {
    constexpr std::uint16_t kLevelColours = 0x2d00;  // a word a level: where its colours are
    constexpr std::uint16_t kDarkColours = 0xacb7;
    constexpr std::uint16_t kBytes = 48;
    const core::Records& r = s_.records;
    const bool light = r.b(core::place::kPaletteGoingLight) != 0;
    if (!shows_a_level() || s_.palette_now.empty() || (r.b(core::place::kPaletteGoingDark) == 0 && !light)) return std::nullopt;
    const core::ProgramData data = level_->data();
    const std::uint16_t level = data.word(static_cast<std::uint16_t>(kLevelColours + r.b(core::place::kLevelNumber) * 2));
    ColourMove move;
    for (std::uint16_t i = 0; i < kBytes; ++i) {
        const std::uint8_t own = data.byte(static_cast<std::uint16_t>(level + i));
        const std::uint8_t dark = data.byte(static_cast<std::uint16_t>(kDarkColours + i));
        move.from.push_back(light ? dark : own);
        move.to.push_back(light ? own : dark);
    }
    move.step = r.b(core::place::kPaletteStep);
    return move;
}

double Session::page_seconds(std::uint16_t ticks_before) const {
    if (end_.active()) return end_.page_seconds();
    if (title_ != nullptr) return title_->page_seconds();
    if (clock_replaced_) return kRetraceSeconds;  // a level's state brought its own timer, so the two readings don't compare
    if (map_ != nullptr) return kRetraceSeconds;
    const auto ticks = static_cast<std::uint16_t>(s_.timer_ticks - ticks_before);
    const double own = run_.own_page_seconds(ticks);
    return own != 0.0 ? own : core::ticks_to_seconds(ticks);
}

}  // namespace app
