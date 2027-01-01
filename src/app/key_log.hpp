// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "core/state.hpp"

namespace app {

// Every key the game was sent, and at which pass of the play loop. With where it started, that's the whole of a run.
struct KeyLog {
    struct Event {
        std::uint32_t step;
        std::uint8_t code;  // as the game takes it: the scan code, with 0x80 for a release
    };
    // A page's spawn view, when the run asked for enemies to come in by the wider picture. The picture's size is the window's, so a
    // replay can't work it out again and reads this instead.
    struct PageSpawn {
        std::uint32_t step = 0;
        core::SpawnView view;
    };
    int level = 0;  // the index
    std::string mode = "level";  // level, game or demo
    int year = 0;
    bool cheats = false;
    bool spawn_by_picture = false;
    // A run taken from the original: what its title left the level, systems::FromTitle's first ten in order. Empty for the engine's
    // own, which start as played_title() does.
    std::vector<int> from_title;
    // Steps counted in the frame loop's passes alone (Session::in_frame_loop), as the original counts them: keys taken from it come
    // at those, and a life lost or a summary takes none.
    bool steps_in_frame_loop = false;
    // The machine's ticks for each warp's fades and each life lost's restart, in turn, which its speed sets (State::next_warp_ticks).
    // A run taken from the original has its machine's; the engine's own has none, and takes the usual.
    std::vector<std::uint16_t> machine_ticks;
    std::vector<Event> events;
    std::vector<PageSpawn> pages;  // by step, in the order the passes came

    bool save(const std::string& path) const;
    bool load(const std::string& path);
    // A walk written by hand, for a test: a number's that many passes, and a key's name goes down on one pass and up on the next, and it can name any letter. +name only goes down, and -name only up. #2 is the key, where 2 is two passes. False on a word it doesn't know.
    bool from_script(const std::string& script);
    std::uint32_t last_step() const { return events.empty() ? 0 : events.back().step; }
    // A page's view, kept once for the pass it's shown on.
    void record_page(std::uint32_t step, const core::SpawnView& view);
    // The view recorded for a pass, or the game's own if it has none.
    core::SpawnView page_view(std::uint32_t step) const;
    // The view the run spawned by on a pass: the one recorded, or the game's own if it recorded none.
    core::SpawnView spawn_at(std::uint32_t step) const { return spawn_by_picture ? page_view(step) : core::SpawnView{}; }
};

// A replay's keys, a pass at a time, and it's over a little after the last of them.
class ReplayKeys {
public:
    explicit ReplayKeys(const KeyLog& log) : log_(log) {}

    // `counts` false: a pass the log's steps don't count, which takes no keys. So many in a row and the frame loop isn't coming back.
    bool poll(std::vector<std::uint8_t>& codes, bool counts = true) {
        constexpr std::uint32_t kPassesAfterTheLast = 60;
        constexpr std::uint32_t kPassesUncounted = 3000;
        if (!counts) return ++uncounted_ < kPassesUncounted && step_ < log_.last_step() + kPassesAfterTheLast;
        uncounted_ = 0;
        while (next_ < log_.events.size() && log_.events[next_].step == step_) codes.push_back(log_.events[next_++].code);
        return step_++ < log_.last_step() + kPassesAfterTheLast;
    }

private:
    const KeyLog& log_;
    std::size_t next_ = 0;
    std::uint32_t step_ = 0;
    std::uint32_t uncounted_ = 0;
};

}  // namespace app
