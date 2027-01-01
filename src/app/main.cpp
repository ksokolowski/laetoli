// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include <SDL.h>

#include <cstdio>
#include <exception>
#include <memory>
#include <utility>
#include <variant>

#include "app/dev_traces.hpp"
#include "app/game_folder.hpp"
#include "app/options.hpp"
#include "app/process_start.hpp"
#include "app/session.hpp"
#include "app/settings.hpp"
#include "app/timedemo.hpp"
#include "app/window_play.hpp"
#include "core/build_id.hpp"
#include "core/game_files.hpp"
#include "core/video.hpp"
#include "formats/sqz.hpp"
#include "systems/level.hpp"

namespace {

using app::Options;
using app::Session;

int play(const Options& o, const core::GameFiles& files, systems::Level level, core::Video& video, systems::FromTitle title) {
    core::State s = systems::start_of_level(level, o.machine, title, &video);
    Session game(files, video, o.machine, std::move(level), std::move(s));
    if (!o.screens_trace.empty()) return app::write_screens_trace(o, game, video);
    if (!o.route_trace.empty()) return app::write_route_trace(o, game);
    if (!o.screens_dump.empty()) return app::write_screens_dump(o, files, game, video);
    if (o.play_game) game.start_at_title(app::clock_year(o));
    if (o.timedemo_window) {
        const auto presenter = app::open_window(o.fullscreen);
        return presenter != nullptr ? app::timedemo(game, presenter.get(), app::kGameArea, {o.picture_hash, o.whole_pictures}) : 1;
    }
    if (o.timedemo) return app::timedemo(game, nullptr, {o.picture_width, o.picture_height}, {o.picture_hash, o.whole_pictures});
    if (!o.shot.empty()) return app::shoot(o, game);
    return app::play_or_replay(o, game, files);
}

int run(const Options& asked) {
    app::plays_full_screen(asked.fullscreen);
    app::use_window_size(asked.window_width, asked.window_height);
    if (asked.handheld) app::use_pad_defaults(app::handheld_pad());
    if (asked.no_config) app::ignore_settings_file();
    if (!asked.replay.empty()) app::keep_settings_file_as_it_is();
    if (asked.save_config) app::save_flags_to_settings(asked);
    app::use_profile(app::profile_style(asked.profile));
    const Options o = app::with_replay_start(asked);
    const std::string folder = app::find_game_folder(o);
    if (folder.empty()) return 1;
    auto opened = core::GameFiles::open(folder);
    if (const auto* error = std::get_if<core::OpenError>(&opened)) return app::say_why_it_stopped((error->file + ": ").c_str(), error->reason.c_str());
    auto video = std::make_unique<core::Video>();
    const core::GameFiles& files = std::get<core::GameFiles>(opened);
    systems::Level level = systems::Level::load(files, o.level, *video);
    if (!o.ends_trace.empty()) return app::write_ends_trace(o, files);
    if (!o.demo_trace.empty()) return app::write_demo_trace(o, level);
    if (!o.mix_trace.empty()) return app::write_mix_trace(o, files, level);
    if (!o.mix_audio.empty()) return app::write_mix_audio(o, files, level);
    if (o.play_demo || o.play_game || !o.screens_trace.empty() || !o.screens_dump.empty()) return play(o, files, std::move(level), *video, app::demo_title());
    if (o.play_level || !o.route_trace.empty()) return play(o, files, std::move(level), *video, o.title_given ? o.title : app::played_title());
    if (!o.map_view && o.shot.empty()) {  // asked for nothing else: the game from its title
        Options game = o;
        game.play_game = true;
        return play(game, files, std::move(level), *video, app::demo_title());
    }
    const core::IndexedFrame frame = systems::draw_map(level, o.camera, video->vram);
    if (!o.shot.empty()) return app::write_shot(o.shot, frame) ? 0 : 1;
    const auto presenter = app::open_window(o.fullscreen);
    return presenter != nullptr ? app::show_until_closed(*presenter, frame, level.palette()) : 1;
}

}  // namespace

int main(int argc, char** argv) {
    app::start_process();
    try {
        Options o;
        if (!app::parse_options(argc, argv, o)) {
            app::print_usage();
            return 2;
        }
        if (o.show_version) {
            std::printf("laetoli %s (%s)\n", core::version(), core::build_id());
            return 0;
        }
        std::fprintf(stderr, "laetoli %s (%s)\n", core::version(), core::build_id());
        return run(o);
    } catch (const formats::BadFile& e) {
        return app::say_why_it_stopped("The game's files can't be read: ", e.what());
    } catch (const std::exception& e) {  // not the game's files: say what failed, and don't blame them
        return app::say_why_it_stopped("Laetoli stopped: ", e.what());
    }
}
