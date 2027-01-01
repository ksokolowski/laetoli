// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "app/replay_hashes.hpp"

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <string>
#include <vector>

#include "app/bug_report.hpp"
#include "app/enhanced_view.hpp"
#include "app/play_fonts.hpp"
#include "app/play_loop.hpp"
#include "app/scene_check.hpp"
#include "app/settings.hpp"
#include "presentation/menu/menu_draw.hpp"
#include "presentation/picture.hpp"
#include "systems/pickup_trace.hpp"
#include "systems/scene_layers.hpp"

namespace app {
namespace {
// A canvas's ARGB as a picture's RGBA, its alpha kept.
presentation::Picture picture_of_canvas(const presentation::Canvas& canvas) {
    presentation::Picture picture;
    picture.width = canvas.pixel_width();
    picture.height = canvas.pixel_height();
    picture.rgba.reserve(canvas.pixels.size() * 4);
    for (const std::uint32_t pixel : canvas.pixels) {
        for (const int shift : {16, 8, 0, 24}) picture.rgba.push_back(static_cast<std::uint8_t>(pixel >> shift));
    }
    return picture;
}

// --over-shot's and --say-waits', if asked for. False if the shot couldn't be written.
bool said_after_run(const Options& o, const Session& game, double longest_wait, const presentation::MenuCanvas& last_canvas) {
    if (o.say_waits) std::fprintf(stderr, "longest page wait: %d ms; ended on level %d\n", static_cast<int>(longest_wait * 1000.0), game.level_index() + 1);
    return o.over_shot.empty() || write_png_rgba(o.over_shot, picture_of_canvas(last_canvas));
}

// The FNV-1a of a page and its colours, and of what's over it.
std::uint64_t page_hash(const Session& game, const presentation::MenuCanvas* over) {
    std::vector<std::uint8_t> bytes;
    game.add_page_to(bytes);
    bytes.insert(bytes.end(), game.palette().begin(), game.palette().end());
    std::uint64_t hash = 0xcbf29ce484222325ULL;
    for (const std::uint8_t byte : bytes) hash = (hash ^ byte) * 0x100000001b3ULL;
    if (over != nullptr) {
        for (const std::uint32_t pixel : over->pixels) hash = (hash ^ pixel) * 0x100000001b3ULL;
        // A Classic overlay is the page's own 320 by 200, and keeps its old hash. A scaled one stands for more, and says which.
        if (over->scale != 1) {
            for (const int value : {over->width, over->height, over->scale}) {
                for (int shift = 0; shift < 32; shift += 8) hash = (hash ^ static_cast<std::uint8_t>(value >> shift)) * 0x100000001b3ULL;
            }
        }
    }
    return hash;
}

void write_page_hash(std::ofstream& out, const Session& game, const presentation::MenuCanvas* over) {
    if (over != nullptr) out << "m ";  // a menu's: a test can leave them out, to compare the game's own
    out << std::hex << page_hash(game, over) << '\n';
}

// A frame loop pass's line: its page's hash, then the timer and the clock as the pass left them, cs:1d67 and cs:1d6b, ds:27f0 and
// ds:27f2, which a page alone needn't show.
void write_loop_line(std::ofstream& out, const Session& game) {
    const core::State& s = game.state();
    out << std::hex << page_hash(game, nullptr) << std::dec << ' ' << s.timer_ticks << ' ' << int{s.timer_phase} << ' ' << s.clock_low << ' ' << s.clock_high << '\n';
}

// --replay-hashes' file of every page, and --loop-hashes' of the frame loop's alone, each if asked for.
struct PageHashes {
    explicit PageHashes(const Options& o) {
        if (!o.replay_hashes.empty()) all.open(o.replay_hashes, std::ios::binary);
        if (!o.loop_hashes.empty()) loop.open(o.loop_hashes, std::ios::binary);
    }
    void add(const Session& game, const presentation::MenuCanvas* over) {
        if (all.is_open()) write_page_hash(all, game, over);
        if (loop.is_open() && over == nullptr && game.in_frame_loop()) write_loop_line(loop, game);
    }
    bool written() const { return all && loop; }
    std::ofstream all;
    std::ofstream loop;
};

// --scene-check's verdict, said. False if any page differed.
bool scenes_whole(const SceneCheck& scenes, const Session& game) {
    const auto first = [](int differ, const std::string& at) { return differ != 0 ? ", first at " + at : std::string(); };
    std::fprintf(stderr, "scene: %d pages, %d differ%s, %d stray cells\n", scenes.pages(), scenes.differ(), first(scenes.differ(), scenes.first()).c_str(), game.video().scene.stray_cells);
    std::fprintf(stderr, "layers: %d differ%s\n", scenes.layers_differ(), first(scenes.layers_differ(), scenes.layers_first()).c_str());
    std::fprintf(stderr, "upscaled by layers, nearest: %d differ%s\n", scenes.nearest_differ(), first(scenes.nearest_differ(), scenes.nearest_first()).c_str());
    std::fprintf(stderr, "tiles made from the map: %d differ%s\n", scenes.map_unlike(), first(scenes.map_unlike(), scenes.map_first()).c_str());
    return scenes.differ() == 0 && scenes.layers_differ() == 0 && scenes.nearest_differ() == 0 && scenes.map_unlike() == 0;
}

// --last-shot's and --between-shot's, if asked for. False if one couldn't be.
bool shots_written(const Options& o, const Session& game, const presentation::PictureStyle& style, const std::vector<std::uint32_t>& over, EnhancedView& between,
                   const PlayText& text) {
    if (!o.between_shot.empty() && !(style.enhanced && between.moving() && write_png_rgba(o.between_shot, between.towards(0.5)))) return false;
    if (o.last_shot.empty()) return true;
    if (!style.enhanced) return write_png(o.last_shot, game.page(), game.palette(), over.empty() ? nullptr : over.data());
    if (const presentation::Picture* wiped = between.wipe_shown()) return write_png_rgba(o.last_shot, *wiped);  // made from the pages before
    EnhancedLevel level;  // the page as Enhanced shows it, without what's over it
    return write_png_rgba(o.last_shot, enhanced_page(game, style, level, style.wide ? Area{o.picture_width, o.picture_height} : kGameArea, text));
}

// The picture between pages, for a shot of it, and what a wide one shows past the view, as a window keeps it, for the shots' margins.
// Without a wide shot, a wider run's recorded view, which was its picture's.
void take_between(Session& game, const Options& o, const presentation::PictureStyle& style, const PlayText& text, EnhancedView& between) {
    const bool wide_level = style.enhanced && style.wide && (!o.last_shot.empty() || !o.between_shot.empty()) && game.shows_a_level();
    if (style.enhanced && (!o.between_shot.empty() || wide_level)) between.take(game, style, style.wide ? Area{o.picture_width, o.picture_height} : kGameArea, text);
    game.state().picture_view = wide_level ? systems::view_surplus(between.drawn()) : game.state().spawn_view;
}

}  // namespace

int replay_to_hashes(Session& game, const KeyLog& keys, const Options& o) {
    PageHashes hashes(o);
    KeyLog log = keys;
    log.events.clear();
    log.steps_in_frame_loop = false;
    ReplayKeys replay(keys);
    PlayHooks hooks;
    presentation::MenuCanvas last_over{0, 0, 1};  // none
    SceneCheck scenes;
    const presentation::PictureStyle style = presentation::use_picture_style(load_settings());
    PlayFonts fonts;
    fonts.load();
    hooks.text = fonts.text_for(style, style.wide ? o.picture_width : 320, style.wide ? o.picture_height : 200);
    EnhancedView between;
    std::ofstream pickups;
    if (!o.pickup_trace.empty()) pickups.open(o.pickup_trace, std::ios::binary);
    hooks.show = [&](const presentation::MenuCanvas* over, std::uint32_t step) {
        game.state().spawn_view = keys.spawn_at(step);
        if (pickups.is_open() && game.shows_a_level()) pickups << systems::pickup_lines(game.state(), game.video().scene.of_page(game.state().front_page), step);
        if (o.scene_check && game.shows_a_level()) scenes.check(game);
        take_between(game, o, style, hooks.text, between);
        hashes.add(game, over);
        last_over = over != nullptr ? *over : presentation::MenuCanvas{0, 0, 1};
    };
    double longest_wait = 0.0;
    hooks.wait = [&](double seconds) { longest_wait = std::max(longest_wait, seconds); };
    hooks.poll = [&](std::vector<std::uint8_t>& codes, bool) { return replay.poll(codes, !keys.steps_in_frame_loop || game.in_frame_loop()); };
    run_play(game, hooks, log);
    if (!said_after_run(o, game, longest_wait, last_over)) return 1;
    if (!o.record.empty()) log.save(o.record);
    if (o.scene_check && !scenes_whole(scenes, game)) return 1;
    return shots_written(o, game, style, last_over.pixels, between, hooks.text) && hashes.written() && (o.pickup_trace.empty() || pickups) ? 0 : 1;
}

}  // namespace app
