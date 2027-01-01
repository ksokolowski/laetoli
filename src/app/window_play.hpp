// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <memory>
#include <string>
#include <vector>

#include "app/key_log.hpp"
#include "app/options.hpp"
#include "app/session.hpp"
#include "core/game_files.hpp"
#include "core/planar.hpp"
#include "presentation/presenter.hpp"

union SDL_Event;

namespace app {

// Where a run starts, for its log, and the keys to play again if it's a replay.
struct PlayStart {
    KeyLog log;
    bool replaying = false;
    bool cheats_by_setting = false;  // the log's cheats are the setting's, which is on unless it says off
    std::string record;
    bool fullscreen = false;   // the window takes the whole screen from the start
    bool frame_stats = false;  // what the pictures cost, said when the run ends
};

bool closes_window(const SDL_Event& event);
// by_panel: a played run's, whose style is the panel's until the settings name one (app::panel_style).
std::unique_ptr<presentation::Presenter> open_window(bool fullscreen = false, bool by_panel = false);
// --window: windows opened from now on are `width` by `height` in pixels, as a panel that size, its style the panel's. 0 for the usual.
void use_window_size(int width, int height);
int show_until_closed(presentation::Presenter& presenter, const core::IndexedFrame& frame, const std::vector<std::uint8_t>& palette);
// The game in a window, each page up for as long as the original keeps it, and the keys read between frames.
// A window, or with --replay and --replay-hashes none.
int play_or_replay(const Options& o, Session& game, const core::GameFiles& files);
// A replay starts where its run did.
Options with_replay_start(Options o);

// --save-config: the flags that are settings too go in the file.
void save_flags_to_settings(const Options& o);

// The clock the program reads at cs:23db. The period's by default, so there's no year screen and the demo plays.
int clock_year(const Options& o);

}  // namespace app
