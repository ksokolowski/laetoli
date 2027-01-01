// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "app/window_play.hpp"

#include <SDL.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <utility>

#include "core/places.hpp"
#include "app/enhanced_view.hpp"
#include "app/settings.hpp"
#include "core/timer.hpp"
#include "app/bug_report.hpp"
#include "app/play_fonts.hpp"
#include "app/play_loop.hpp"
#include "app/replay_hashes.hpp"
#include "presentation/audio_output.hpp"
#include "presentation/frame_counters.hpp"
#include "presentation/input/action_map.hpp"
#include "presentation/input/actions.hpp"
#include "presentation/input/gamepad.hpp"
#include "presentation/menu/menu_data.hpp"
#include "presentation/picture.hpp"
#include "presentation/menu/menu_keys.hpp"
#include "presentation/ticker.hpp"
#include "systems/boss.hpp"
#include "systems/keyboard.hpp"
#include "systems/sound_player.hpp"
#include "systems/sound_render.hpp"

namespace app {

bool closes_window(const SDL_Event& event) {
    return event.type == SDL_QUIT || (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_ESCAPE);
}

namespace {
int window_width = 0;  // use_window_size's, 0 when not asked for
int window_height = 0;
}  // namespace

void use_window_size(int width, int height) {
    window_width = width;
    window_height = height;
}

std::unique_ptr<presentation::Presenter> open_window(bool fullscreen, bool by_panel) {
    auto presenter = std::make_unique<presentation::Presenter>("Laetoli");
    const bool sized = window_width > 0 && window_height > 0 && !fullscreen;
    SDL_DisplayMode panel{};
    if (sized) {
        panel.w = window_width;
        panel.h = window_height;
    } else if (SDL_GetDesktopDisplayMode(0, &panel) != 0) {
        panel.h = 0;
    }
    if (by_panel && presenter->ok() && panel.h > 0) use_panel_style(panel_style(panel.w, panel.h, SDL_GetCPUCount()));
    presenter->set_style(presentation::picture_style(load_settings()));
    if (presenter->ok() && sized) presenter->hold_output_size(window_width, window_height);
    if (presenter->ok() && fullscreen) presenter->fill_screen();
    if (presenter->ok()) return presenter;
    std::fprintf(stderr, "can't open a window: %s\n", SDL_GetError());
    return nullptr;
}

int show_until_closed(presentation::Presenter& presenter, const core::IndexedFrame& frame, const std::vector<std::uint8_t>& palette) {
    constexpr int kCursorCheckMs = 250;
    for (;;) {
        presenter.show(frame, palette);
        SDL_Event event;
        if (SDL_WaitEventTimeout(&event, kCursorCheckMs) == 0 || presenter.handle(event)) continue;
        if (closes_window(event)) return 0;
    }
}

namespace {

std::uint8_t code_of_key(const presentation::KeyBindings& keys, bool by_place, SDL_Scancode key) {
    return by_place ? presentation::placed_code(SDL_GetScancodeName(key)) : keys.code_of(key);
}

// The player's keys and pad, as the settings have them.
struct Controls {
    presentation::KeyBindings keys;
    presentation::Gamepad pad;

    explicit Controls(const app::Settings& settings) : keys(settings), pad(settings) {}
    void configure(const app::Settings& now) {
        keys = presentation::KeyBindings(now);
        pad.configure(now);
    }
};

// The keys since the last call, as the game takes them, if there's anywhere to put them, and what's typed as text. Text ends a call,
// so a key after it comes after it. The editor takes a held key's repeats; nothing else does, or a held Esc would shut the menu it
// opened. False once the window's closed.
bool read_events(presentation::Presenter& presenter, Controls& controls, bool by_place, std::vector<std::uint8_t>* codes, std::string& typed) {
    SDL_Event event;
    while (SDL_PollEvent(&event) != 0) {
        if (presenter.handle(event)) continue;
        if (event.type == SDL_QUIT) return false;
        if (controls.pad.handle(event, by_place, codes)) continue;
        if (event.type == SDL_TEXTINPUT) {
            typed += event.text.text;
            return true;
        }
        if ((event.type != SDL_KEYDOWN && event.type != SDL_KEYUP) || (event.key.repeat != 0 && SDL_IsTextInputActive() == SDL_FALSE) || codes == nullptr) continue;
        const std::uint8_t code = code_of_key(controls.keys, by_place, event.key.keysym.scancode);
        if (code == 0) continue;
        codes->push_back(static_cast<std::uint8_t>(event.type == SDL_KEYDOWN ? code : code | systems::kScanRelease));
    }
    return true;
}

// The keyboard's text for the menu's editor. SDL's text input is on only while the editor's open, or a held key in play could bring
// up the system's accents. A replay has no text, so in the editor its keys type what they're named: letters in lower case, and spaces.
struct Typing {
    std::string text;
    bool on = false;

    Typing() { SDL_StopTextInput(); }

    void turn(bool editing) {
        on = editing;
        editing ? SDL_StartTextInput() : SDL_StopTextInput();
    }

    void add_replayed(const std::vector<std::uint8_t>& codes, std::size_t from) {
        for (std::size_t i = from; on && i < codes.size(); ++i) {
            if ((codes[i] & systems::kScanRelease) != 0) continue;
            const char* name = presentation::placed_name(codes[i]);
            if (codes[i] == presentation::kPlacedSpace) text += ' ';
            else if (name != nullptr && name[0] != '\0' && name[1] == '\0') text += static_cast<char>(std::tolower(static_cast<unsigned char>(name[0])));
        }
    }
};

// A setting of 0 to 100 as a level, and anything else as the nearest of those.
float level_of(const std::string& setting) { return static_cast<float>(std::clamp(std::strtol(setting.c_str(), nullptr, 10), 0L, 100L)) / 100.0f; }

// The settings "audio" (hq, faithful or off) and "stereo" (0 to 100, how far apart an Amiga's left and right voices are; 0 is mono, as a card plays it).
std::unique_ptr<presentation::AudioOutput> open_audio(const app::Settings& settings, const core::GameFiles& files, const core::ProgramData& data) {
    const auto setting = [&](const char* name) {
        const auto found = settings.find(name);
        return found != settings.end() ? found->second : presentation::setting_default(name);
    };
    const std::string audio = setting("audio");
    auto output = std::make_unique<presentation::AudioOutput>(std::make_unique<systems::SoundPlayer>(data, files.unpacked("SAMPLE"), files.unpacked("TITUS as packed")),
                                                              audio == "faithful" ? systems::SoundRenderer::Quality::Faithful : systems::SoundRenderer::Quality::Hq, level_of(setting("stereo")), audio != "off");
    output->set_levels(level_of(setting("music_volume")), level_of(setting("sfx_volume")), level_of(setting("stereo")));
    if (audio != "off" && !output->ok()) std::fprintf(stderr, "no sound: %s\n", SDL_GetError());
    return output;
}

// What the sound's settings are now, as Options changes them: each reaches the player at once.
class LiveSound {
public:
    LiveSound(presentation::AudioOutput& audio, const app::Settings& settings) : audio_(audio), settings_(settings) {}

    void change(const std::string& key, const std::string& value) {
        settings_[key] = value;
        if (key == "audio") {
            if (value != "off") audio_.set_quality(value == "faithful" ? systems::SoundRenderer::Quality::Faithful : systems::SoundRenderer::Quality::Hq);
            audio_.set_on(value != "off");
            if (value != "off" && !audio_.ok()) std::fprintf(stderr, "no sound: %s\n", SDL_GetError());
        }
        audio_.set_levels(level_of(setting("music_volume")), level_of(setting("sfx_volume")), level_of(setting("stereo")));
    }
    std::string device() {
        if (setting("audio") == "off") return "Off";
        return audio_.ok() ? "Working" : "Didn't start";
    }

private:
    std::string setting(const char* name) const {
        const auto found = settings_.find(name);
        return found != settings_.end() ? found->second : presentation::setting_default(name);
    }

    presentation::AudioOutput& audio_;
    app::Settings settings_;
};

void connect_audio(presentation::AudioOutput& audio, Session& game) {
    game.state().sound_out = [&audio](std::uint8_t sound) { audio.start_effect(sound); };
    game.state().sound_toggle = [&audio] { audio.toggle(); };
    game.set_music_out([&audio](int place, const std::vector<std::uint8_t>& module, bool in_demo) { audio.start_music(place, module, in_demo); });
    game.start_music();
}

}  // namespace

namespace {

// What a page records of the wider spawn, or the run it plays again.
struct SpawnLog {
    bool by_picture = false;
    std::uint32_t step = 0;
    KeyLog* log = nullptr;
    const KeyLog* replay = nullptr;
};

// What Enhanced's widescreen shows past the view, so its margin has the game's sprites there, whatever the spawn. And its spawn, if the
// player asked for it: enemies come in by the whole picture. A replay reads the spawn view its run recorded, so another window still
// plays the same game. Classic, a demo and every gate keep the game's own spawn view.
void keep_spawn_view(Session& game, const presentation::Presenter& presenter, const EnhancedView& enhanced, const SpawnLog& spawn) {
    const presentation::PictureStyle& style = presenter.style();
    const bool wide = style.enhanced && style.wide && game.shows_a_level();
    const core::SpawnView view = wide ? systems::view_surplus(enhanced.drawn()) : core::SpawnView{};
    game.state().picture_view = view;
    if (spawn.replay != nullptr) {
        game.state().spawn_view = spawn.replay->spawn_at(spawn.step);
        return;
    }
    if (!wide || !spawn.by_picture || !style.spawn_by_picture || game.state().demo_mode != 0) {
        game.state().spawn_view = {};
        return;
    }
    game.state().spawn_view = view;
    spawn.log->spawn_by_picture = true;
    spawn.log->record_page(spawn.step, view);
}

// The page, and what's over it, and the window's title if the level's changed.
void show_page(presentation::Presenter& presenter, Session& game, EnhancedView& enhanced, const presentation::MenuCanvas* over, std::string& title,
               const SpawnLog& spawn, const PlayText& text) {
    const presentation::Overlay overlay = over != nullptr ? presentation::overlay_of(*over) : presentation::Overlay{};
    const presentation::Overlay* under = overlay.empty() ? nullptr : &overlay;
    if (game.window_title() != title) {
        title = game.window_title();
        presenter.set_title(title);
    }
    if (const systems::BigPicture* big = game.big_picture()) {
        presenter.show_big(big->pixels, systems::BigPicture::kWidth, systems::BigPicture::kHeight, big->palette, under);
        game.state().spawn_view = {};
        game.state().picture_view = {};
        return;
    }
    show_game_page(presenter, game, enhanced, over, text);
    keep_spawn_view(game, presenter, enhanced, spawn);
}

// This run's log: where it started, and the spawn view it begins with. A replay keeps the one it was recorded with.
KeyLog log_for(const KeyLog& start, bool replaying, const Settings& settings) {
    KeyLog log = start;
    log.events.clear();
    log.steps_in_frame_loop = false;  // what's recorded counts every pass
    if (!replaying) log.spawn_by_picture = presentation::picture_style(settings).spawn_by_picture;
    return log;
}

// A kept log, and the game's own page if it stopped at something not written yet.
// The run, and with --frame-stats (a window to describe) what its pictures cost, by stage, and where it ran.
PlayEnd run_with_stats(Session& game, const PlayHooks& hooks, KeyLog& log, const presentation::Presenter* stats_for, const EnhancedView& enhanced) {
    const PlayEnd end = run_play(game, hooks, log);
    if (stats_for == nullptr) return end;
    const presentation::LayeredPicture::Kept kept = enhanced.kept();
    std::fputs(presentation::frame_counters().report({stats_for->describe(), kept.bytes, kept.parts, kept.peak_bytes, kept.made, kept.made_ahead, kept.shown_ahead, kept.sprites_made_ahead, kept.sprites_shown_ahead}).c_str(), stderr);
    return end;
}

int finish_play(presentation::Presenter& presenter, Session& game, const KeyLog& log, const PlayStart& start, PlayEnd end) {
    if (!start.record.empty()) log.save(start.record);
    if (end == PlayEnd::Left || start.replaying) return 0;
    game.say_where_it_stopped(0);
    const std::string dir = write_bug_report(game, log, "The game stopped at something not written yet.");
    if (!dir.empty()) std::fprintf(stderr, "bug report: %s\n", dir.c_str());
    presenter.set_title(game.title_when_stopped());
    return show_until_closed(presenter, game.page(), game.palette());
}

// When a picture presented at `when` is drawn for. Where refreshes are known (KMSDRM), a refresh before it's seen: one is seen at least
// about 10 ms after its present on the A13, the page's mostly a refresh after the next, and pictures drawn for when they're seen would
// pass the places the game has made before the next page's (laetoli finding 0084). Elsewhere, when it's seen.
double placed_for(const presentation::Presenter& presenter, double when) {
    const presentation::Refreshes known = presenter.refreshes();
    if (known.seen <= 0.0) return presenter.seen_after(when);
    return presentation::seen_when(known, when) - known.period;
}

// A page against the display: left unshown if the display can't show every page and it's behind, and a slide drawn where it is
// when it's seen, the refresh after its work. `seconds` is the page's time, as the last wait had it, and `work` the last presented
// page's own, its wait for the display left out; `over` what was over the page shown.
class DisplayPace {
public:
    double seconds = 0.0;
    double work = 0.0;
    const presentation::MenuCanvas* over = nullptr;

    void before(presentation::Presenter& presenter, EnhancedView& view, const presentation::Ticker& ticker) {
        const double now = presentation::Ticker::now();
        const double refresh = presenter.refresh_seconds();
        due_ = ticker.deadline();
        presenter.hold_next(presentation::hold_present(now - due_, seconds, refresh, work, held_last_));
        held_last_ = presenter.holding();
        view.shown_late(presentation::slide_at(placed_for(presenter, now + work), due_, seconds, refresh, lag_), presenter.holding());
    }

    // After a page presented: how long from when it was due to its present, into that average, and on a display slower than the pages,
    // how late it was seen, into the lag's.
    void after(const presentation::Presenter& presenter, bool held) {
        constexpr double kWeight = 1.0 / 16;
        if (held) return;
        const double work_since_due = std::max(presenter.submitted_at() - due_, 0.0);
        page_work_ = page_work_ == 0.0 ? work_since_due : page_work_ + (work_since_due - page_work_) * kWorkWeight;
        if (seconds <= 0.0 || seconds >= presenter.refresh_seconds()) return;
        const double behind = presenter.presented_at() - due_;
        lag_ = lag_ == 0.0 ? behind : lag_ + (behind - lag_) * kWeight;
    }

    double page_work() const { return page_work_; }

private:
    static constexpr double kWorkWeight = 1.0 / 8;
    double due_ = 0.0;
    double lag_ = 0.0;
    double page_work_ = 0.0;
    bool held_last_ = false;  // put() clears the presenter's own once the page is skipped
};

int play_in_window(Session& game, const core::GameFiles& files, const core::ProgramData& data, const PlayStart& start) {
    const auto presenter = open_window(start.fullscreen, !start.replaying);
    if (presenter == nullptr) return 1;
    const app::Settings settings = app::load_settings();
    Controls controls(settings);
    const auto audio = open_audio(settings, files, data);
    connect_audio(*audio, game);
    LiveSound sound(*audio, settings);
    KeyLog log = log_for(start.log, start.replaying, settings);
    if (start.cheats_by_setting) log.cheats = settings.count("cheats") == 0 || settings.at("cheats") != "off";
    presentation::Ticker ticker;
    std::string title;
    ReplayKeys replay(start.log);
    PlayFonts fonts;
    fonts.load();
    PlayHooks hooks;
    hooks.text = fonts.text_for(*presenter);
    EnhancedView enhanced;
    hooks.follow = [&](OverAt at) { enhanced.follow(std::move(at)); };
    presentation::frame_counters().reset();
    DisplayPace pace;
    hooks.show = [&](const presentation::MenuCanvas* over, std::uint32_t step) {
        pace.over = over;
        pace.before(*presenter, enhanced, ticker);
        const double began = presentation::Ticker::now();
        const bool held = presenter->holding();
        show_page(*presenter, game, enhanced, over, title, {!start.replaying, step, &log, start.replaying ? &start.log : nullptr}, fonts.text_for(*presenter));
        if (!held) pace.work = presentation::Ticker::now() - began - presenter->swap_seconds();
        pace.after(*presenter, held);
        if (start.frame_stats) presentation::frame_counters().end_page();
    };
    hooks.wait = [&](double seconds) {
        pace.seconds = seconds;
        wait_moving(*presenter, enhanced, ticker, seconds, pace.over, pace.page_work());
    };
    Typing typing;
    hooks.poll = [&](std::vector<std::uint8_t>& codes, bool by_place) {
        const bool window_open = read_events(*presenter, controls, by_place, start.replaying ? nullptr : &codes, typing.text);
        if (!start.replaying) return window_open;
        const std::size_t from = codes.size();
        const bool more = replay.poll(codes, !start.log.steps_in_frame_loop || game.in_frame_loop());
        typing.add_replayed(codes, from);
        return window_open && more;
    };
    hooks.typed = [&] { return std::exchange(typing.text, std::string()); };
    hooks.notes = true;
    hooks.pad_button = [&](bool wanted) {
        controls.pad.capture(wanted);
        return controls.pad.take_captured();
    };
    hooks.menu.typing = [&](bool on) { typing.turn(on); };
    hooks.menu.report = [&](const ReportForm& form) {
        const std::string dir = write_bug_report(game, log, "Asked for with the report key.", &form);
        std::fprintf(stderr, "bug report: %s\n", dir.empty() ? "couldn't be written" : dir.c_str());
        return dir;
    };
    app::Settings picture = settings;
    hooks.menu.preview = [&](const std::string& key, const std::string& value) {
        sound.change(key, value);
        picture[key] = value;
        presenter->set_style(presentation::picture_style(picture));  // the style's instant, as Olduvai's
        hooks.text = fonts.text_for(*presenter);
    };
    hooks.menu.applied = [&](const app::Settings& now) { controls.configure(now); };
    hooks.menu.sound_device = [&] { return sound.device(); };
    return finish_play(*presenter, game, log, start, run_with_stats(game, hooks, log, start.frame_stats ? presenter.get() : nullptr, enhanced));
}


}  // namespace

int play_or_replay(const Options& o, Session& game, const core::GameFiles& files) {
    constexpr std::uint16_t kCheckpoint = 0x6bad;
    PlayStart start;
    start.log.level = o.level;
    start.log.mode = o.play_game ? "game" : (o.play_demo ? "demo" : "level");
    start.log.year = clock_year(o);
    start.log.cheats = o.cheats;
    start.cheats_by_setting = !o.cheats_said && o.replay.empty();  // a kept run has what it was played with
    start.record = o.record;
    start.frame_stats = o.frame_stats;
    start.fullscreen = o.fullscreen;
    // A replay's or a script's pages are its keys' alone, so it has no file unless told one.
    game.set_save_file(!o.save_file.empty() ? o.save_file : o.replay.empty() && o.key_script.empty() ? save_path() : std::string());
    if (o.checkpoint_x >= 0) {
        game.state().records.set_w(kCheckpoint, static_cast<std::uint16_t>(o.checkpoint_x));
        game.state().records.set_w(kCheckpoint + 2, static_cast<std::uint16_t>(o.checkpoint_y));
    }
    if (o.at_x >= 0 && !game.begin_at(static_cast<std::uint16_t>(o.at_x), static_cast<std::uint16_t>(o.at_y))) std::fprintf(stderr, "--at: only with --play level, on a level\n");
    if (!o.key_script.empty()) {
        if (!start.log.from_script(o.key_script)) {
            std::fprintf(stderr, "a word in the key script isn't known\n");
            return 1;
        }
        start.replaying = true;
        if (!o.replay_hashes.empty()) return replay_to_hashes(game, start.log, o);
    }
    if (!o.replay.empty()) {
        if (!start.log.load(o.replay)) {
            std::fprintf(stderr, "%s: not a run's keys\n", o.replay.c_str());
            return 1;
        }
        start.replaying = true;
        game.feed_machine_ticks(start.log.machine_ticks);
        if (!o.replay_hashes.empty() || !o.loop_hashes.empty()) return replay_to_hashes(game, start.log, o);
    }
    return play_in_window(game, files, game.data(), start);
}

Options with_replay_start(Options o) {
    if (o.replay.empty()) return o;
    KeyLog log;
    if (!log.load(o.replay)) return o;
    o.level = log.level;
    o.year = log.year;
    o.cheats = log.cheats;
    o.play_game = log.mode == "game";
    o.play_demo = log.mode == "demo";
    o.play_level = log.mode == "level";
    constexpr std::size_t kTitleValues = 10;
    if (log.from_title.size() == kTitleValues) {
        o.title = from_title_values(log.from_title.data());
        o.title_given = true;
    }
    return o;
}

void save_flags_to_settings(const Options& o) {
    Settings settings = load_settings();
    if (o.game_dir != ".") settings["game_dir"] = o.game_dir;
    for (const auto& [key, value] : profile_style(o.profile)) settings[key] = value;
    if (o.year != 0) settings["year"] = std::to_string(o.year);
    if (o.cheats_said) settings["cheats"] = o.cheats ? "on" : "off";
    if (!save_settings(settings)) std::fprintf(stderr, "%s: couldn't be written\n", settings_path().c_str());
}

int clock_year(const Options& o) {
    if (o.year != 0) return o.year;
    const Settings settings = load_settings();
    const auto found = settings.find("year");
    return found != settings.end() ? static_cast<int>(std::strtol(found->second.c_str(), nullptr, 10)) : 0;
}

}  // namespace app
