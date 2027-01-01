// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "app/timedemo.hpp"

#include <SDL.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <vector>

#include "app/enhanced_view.hpp"
#include "app/settings.hpp"
#include "app/window_play.hpp"
#include "core/sha256.hpp"
#include "presentation/frame_counters.hpp"

namespace app {
namespace {

// The page in the window, and its events read. False once it's been closed.
// What the wider picture shows past the view, for the margin's sprites, as a window keeps it.
void keep_picture_view(Session& game, const presentation::PictureStyle& style, const EnhancedView& enhanced) {
    const bool wide = style.enhanced && style.wide && game.shows_a_level();
    game.state().picture_view = wide ? systems::view_surplus(enhanced.drawn()) : core::SpawnView{};
}

bool show_page(presentation::Presenter& window, Session& game, EnhancedView& enhanced) {
    show_game_page(window, game, enhanced, nullptr);
    enhanced.make_ahead(window.presented_at() + window.refresh_seconds() / 2 - presentation::Ticker::now());  // as play does
    keep_picture_view(game, window.style(), enhanced);
    SDL_Event event;
    while (SDL_PollEvent(&event) != 0) {
        if (!window.handle(event) && closes_window(event)) return false;
    }
    return true;
}

// What a timedemo shows and how long it took. The hashing isn't timed.
struct DemoRun {
    using Clock = std::chrono::steady_clock;

    void report(const Session& game, bool in_a_window) const;
    void hash_page(const Session& game, core::Sha256& into) {
        page.clear();
        game.add_page_to(page);
        into.add(page.data(), page.size());
    }

    core::Sha256 play_pages;
    core::Sha256 ending_pages;
    std::vector<std::uint8_t> page;  // the one being hashed
    Clock::duration in_engine{};
    Clock::duration in_window{};
    Clock::duration slowest{};
    double game_seconds = 0.0;
    int pages = 1;
    int flips = 0;
};

void DemoRun::report(const Session& game, bool in_a_window) const {
    const auto seconds_of = [](Clock::duration d) { return std::chrono::duration<double>(d).count(); };
    const double seconds = seconds_of(in_engine + in_window);
    std::printf("timedemo: pages=%d flips=%d stopped=cs:%04x play=%s ending=%s\n", pages, flips, game.stopped_at(), play_pages.hex().c_str(), ending_pages.hex().c_str());
    std::printf("timedemo: %.3f s, %.0f pages a second, %.0f times real time\n", seconds, (pages + flips) / seconds, game_seconds / seconds);
    if (in_a_window) std::printf("timedemo: engine %.3f s, window %.3f s, slowest page %.2f ms\n", seconds_of(in_engine), seconds_of(in_window), seconds_of(slowest) * 1000.0);
}

// With Enhanced set, the picture a window would show, in `area`, through the same view, and with smooth motion one picture between
// pages.
// A hash of every picture composed: FNV over its size and its bytes, eight at a time.
struct PictureHash {
    bool wanted = false;
    std::uint64_t hash = 1469598103934665603ULL;
    void add(const presentation::Picture& picture) {
        if (!wanted) return;
        constexpr int kWord = 8;
        constexpr int kHalf = 32;
        hash = presentation::mixed(hash, static_cast<std::uint64_t>(picture.width) << kHalf | static_cast<std::uint64_t>(picture.height));
        for (std::size_t i = 0; i + kWord <= picture.rgba.size(); i += kWord) {
            std::uint64_t word = 0;
            std::memcpy(&word, picture.rgba.data() + i, sizeof word);
            hash = presentation::mixed(hash, word);
        }
    }
};

void take_picture(const Session& game, const presentation::PictureStyle& style, Area area, EnhancedView& view, PictureHash& hash) {
    if (!style.enhanced || !game.shows_a_level()) return;
    hash.add(view.take(game, style, area));
    if (view.moving()) hash.add(view.towards(0.5));
    view.arrived();
}

}  // namespace

int timedemo(Session& game, presentation::Presenter* window, Area area, PictureChecks checks) {
    using Clock = DemoRun::Clock;
    DemoRun run;
    EnhancedView enhanced;
    enhanced.draw_whole_always(checks.whole);
    PictureHash pictures{checks.hash};
    if (window != nullptr && checks.hash) window->hash_shown(&pictures.hash);  // in a window, what it showed
    const presentation::PictureStyle style = presentation::use_picture_style(load_settings());
    const Area shown = style.wide ? area : kGameArea;
    presentation::frame_counters().reset();
    run.hash_page(game, run.play_pages);
    if (window != nullptr && !show_page(*window, game, enhanced)) return 0;
    for (;;) {
        const bool was_ending = game.in_ending();
        const std::uint16_t before = game.state().timer_ticks;
        const auto start = Clock::now();
        const bool more = game.next_page();
        const Clock::duration engine = Clock::now() - start;
        run.in_engine += engine;
        if (!more) break;
        run.game_seconds += game.page_seconds(before);
        if (game.in_ending() != was_ending) continue;  // the frame that ends the level shows nothing new
        run.hash_page(game, was_ending ? run.ending_pages : run.play_pages);
        ++(was_ending ? run.flips : run.pages);
        if (window == nullptr) {
            take_picture(game, style, shown, enhanced, pictures);
            keep_picture_view(game, style, enhanced);
            presentation::frame_counters().end_page();
            continue;
        }
        const auto shown_from = Clock::now();
        if (!show_page(*window, game, enhanced)) return 0;
        presentation::frame_counters().end_page();
        const Clock::duration taken = Clock::now() - shown_from;
        run.in_window += taken;
        run.slowest = std::max(run.slowest, engine + taken);
    }
    run.report(game, window != nullptr);
    if (pictures.wanted) std::printf("picture hash: %016llx\n", static_cast<unsigned long long>(pictures.hash));
    const presentation::LayeredPicture::Kept kept = enhanced.kept();
    std::fputs(presentation::frame_counters().report({window != nullptr ? window->describe() : std::string(), kept.bytes, kept.parts, kept.peak_bytes, kept.made, kept.made_ahead, kept.shown_ahead, kept.sprites_made_ahead, kept.sprites_shown_ahead}).c_str(), stdout);
    return 0;
}

}  // namespace app
