// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "systems/camera.hpp"
#include "systems/level.hpp"

namespace app {

// What the command line asks for.
struct Options {
    bool show_version = false;
    bool no_config = false;  // the settings file isn't read or written
    bool handheld = false;  // a handheld's launcher: the pad starts in Olduvai's Nintendo layout, beneath play.json
    std::string profile;  // dos or hd: this run's style, over play.json's
    bool save_config = false;  // what these flags set goes in it
    bool scene_check = false;  // a dev aid: with --replay-hashes, each level page drawn back from its scene and compared
    std::string game_dir = ".";
    std::string shot;
    std::string demo_trace;
    std::string mix_trace;
    std::string mix_events;
    std::string mix_audio;
    bool mix_faithful = false;
    bool play_demo = false;
    bool play_level = false;
    bool play_game = false;
    std::string screens_trace;
    std::string replay;  // the keys of a run, to play again
    int checkpoint_x = -1;  // a dev aid: where a life comes back, as --checkpoint X,Y, to reach a place by giving up one
    int checkpoint_y = -1;
    int at_x = -1;  // a dev aid: the level begun with the player here, as --at X,Y: a bug report says where it was
    int at_y = -1;
    std::string key_script;  // or a walk written by hand: KeyLog::from_script's words
    std::string replay_hashes;  // with it, no window: a hash of each page, to a file
    std::string loop_hashes;  // the same, of the frame loop's pages alone, as the original's shows them: for a test held to it
    std::string last_shot;  // a dev aid: with --replay-hashes, the last page shown and what's over it, as a PNG
    int picture_width = 320;  // a dev aid: with those and widescreen set, as --picture-area WxH, how much of the world a shot shows,
    int picture_height = 200;  // in the game's pixels with the status bar, as a window that shape would
    std::string between_shot;  // a dev aid: with that and Enhanced, half way from the page before the last to the last, as a PNG
    std::string record;  // the keys of this run, to a file when it ends
    std::string over_shot;  // with --replay-hashes: what was last drawn over the page, a menu or a mark, at its own size, as a PNG
    std::string save_file;  // where a kept level is written and read: the player's own save if empty, and nowhere for a replay
    std::string ends_trace;  // a dev aid: each way back to the title, for a test
    std::string screens_dump;  // a dev aid: the screens' planes, to files in a directory
    int year = 0;  // the clock's year, as --year. 0 is the settings' or the period's
    std::string screens_keys;
    std::string route_trace;
    std::string pickup_trace;  // a dev aid: with --replay-hashes, each moving pickup on each level page, as a line
    int route_pickup = 0;
    int route_kind = 0;
    bool timedemo = false;
    bool timedemo_window = false;
    bool picture_hash = false;  // a dev aid: with --timedemo demo and Enhanced, a hash of every picture composed
    bool whole_pictures = false;  // a dev aid: every picture drawn whole, for that hash to hold the changed-only drawing to
    bool fullscreen = false;  // the whole screen from the start, as Alt+Enter gives: what a handheld's launcher asks for
    int window_width = 0;  // a dev aid: with --window WxH, the window's output in pixels, as a panel that size's, and its style
    int window_height = 0;
    bool say_waits = false;  // with --replay-hashes: the longest a page was to stay up, and the level it ended on, said at the end
    bool frame_stats = false;  // what Enhanced's pictures cost, printed when the run ends
    bool cheats = false;
    bool cheats_said = false;  // --cheats was given, so the setting isn't asked
    int frames = 0;
    std::vector<std::uint16_t> warp_ticks;
    systems::MachineCode machine{0xe192, 3};  // the reference machine's, which decide its bonus letters and its camera
    systems::FromTitle title;
    bool title_given = false;  // a replay's own: --play level starts from `title`, not played_title()
    int level = 0;  // the index: the player's number, less one
    systems::Camera camera{0, 0, 0};
    bool map_view = false;  // a dev aid: --camera, with no --play, holds the level's picture still there
};

// False if it isn't understood.
// systems::FromTitle from its first ten, in order, as --demo-start and a replay's "title" give them.
systems::FromTitle from_title_values(const int* v);

bool parse_options(int argc, char** argv, Options& o);
void print_usage();

}  // namespace app
