// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "app/dev_traces.hpp"

#include <memory>

#include <functional>

#include "systems/end_screens.hpp"
#include "systems/year_screen.hpp"

#include <algorithm>
#include <array>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

#include "core/places.hpp"
#include "core/program_data.hpp"
#include "systems/frame.hpp"
#include "systems/keyboard.hpp"
#include "systems/sound_player.hpp"
#include "systems/sound_render.hpp"

namespace app {
namespace {

// One line of "B", "E sound" or "M place demo", as the original's run went. True if it was a block that mixed.
bool next_mix_event(std::istream& events, const std::string& kind, const core::GameFiles& files, const core::ProgramData& data, systems::SoundPlayer& player) {
    if (kind == "B") return player.mix_block();
    int place = 0;
    int demo = 0;
    if (kind == "E") {
        events >> place;
        player.start_effect(place);
    } else if (kind == "M") {
        events >> place >> demo;
        const std::string name = systems::music_file_name(data, place);
        if (!name.empty()) player.start_music(place, files.unpacked(name), demo == 1);
    }
    return false;
}

std::uint32_t crc32_of(const std::uint8_t* bytes, std::size_t size, std::uint32_t crc = 0) {
    crc = ~crc;
    for (std::size_t i = 0; i < size; ++i) {
        crc ^= bytes[i];
        for (int bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

// Keys from the original's own run, a line each time a page read them: the key last seen, then what's held.
void set_screen_keys(const std::string& line, core::State& s) {
    std::istringstream in(line);
    unsigned any = 0;
    in >> std::hex >> any;
    s.any_key = static_cast<std::uint8_t>(any);
    for (std::uint16_t i = 0; i < 0x80; ++i) s.records.set_b(static_cast<std::uint16_t>(core::place::kKeyTable + i), 0);
    unsigned code = 0;
    while (in >> std::hex >> code) s.records.set_b(static_cast<std::uint16_t>(core::place::kKeyTable + code), 0xff);
}

std::string screen_line(const systems::TitleSequence& title, core::Video& video) {
    constexpr int kPlaneBytes = 0x2000;
    std::vector<std::uint8_t> dac = title.palette();
    if (!title.mode_13h()) dac.resize(48);
    for (std::uint8_t& v : dac) v = static_cast<std::uint8_t>(v * 4);
    std::uint32_t memory = 0;
    if (title.mode_13h()) {
        memory = crc32_of(title.picture().data(), title.picture().size());
    } else {
        for (int p = 0; p < core::Planar::kPlanes; ++p) memory = crc32_of(&video.vram.at(p, 0), kPlaneBytes, memory);
    }
    std::array<char, 64> line{};
    std::snprintf(line.data(), line.size(), "%d %04x %08x %08x %d\n", title.mode_13h() ? 1 : 0, title.card_start(), crc32_of(dac.data(), dac.size()), memory, title.nothing_yet() ? 1 : 0);
    return line.data();
}

// On through the map to where it leads, and for the demo, out of it by a key and back to the title.
void trace_past_the_title(Session& game, std::ofstream& out) {
    constexpr int kPagesToLevel = 100000;
    constexpr int kPagesInDemo = 30;
    constexpr std::uint8_t kAnyKey = 0x1e;
    constexpr double kLongestPage = 1.0;
    double longest = 0.0;
    for (int page = 0; page < kPagesToLevel && game.in_map(); ++page) {
        const std::uint16_t before = game.state().timer_ticks;
        if (!game.next_page()) break;
        longest = std::max(longest, game.page_seconds(before));
    }
    for (int page = 0; page < kPagesInDemo; ++page) {  // the level's first frames
        const std::uint16_t before = game.state().timer_ticks;
        if (!game.next_page()) break;
        longest = std::max(longest, game.page_seconds(before));
    }
    out << "P " << (longest > kLongestPage ? "a page stays up too long: " : "pages keep time: ") << longest << '\n';
    out << "L " << game.level_index() << ' ' << static_cast<int>(game.state().records.b(core::place::kDifficulty)) << '\n';
    if (game.state().demo_mode != 1) return;
    for (int page = 0; page < kPagesInDemo && game.next_page(); ++page) {
    }
    systems::key_event(game.state(), kAnyKey);
    for (int page = 0; page < kPagesToLevel && game.title() == nullptr; ++page) {
        if (!game.next_page()) break;
    }
    out << (game.title() != nullptr ? "back at the title\n" : "not back at the title\n");
}

}  // namespace

// A PGM of colour indices.
bool write_shot(const std::string& path, const core::IndexedFrame& frame) {
    std::ofstream f(path, std::ios::binary);
    f << "P5\n" << core::IndexedFrame::kWidth << ' ' << core::IndexedFrame::kHeight << "\n15\n";
    f.write(reinterpret_cast<const char*>(frame.pixels.data()), static_cast<std::streamsize>(frame.pixels.size()));
    return static_cast<bool>(f);
}

// One line at the head of each frame, for the comparison with the original (docs/METHOD.md).
int write_demo_trace(const Options& o, systems::Level& level) {
    std::ofstream f(o.demo_trace, std::ios::binary);
    core::State s = systems::start_of_level(level, o.machine, o.title);
    const core::ProgramData data = level.data();
    std::size_t warps = 0;
    for (int frame = 0; frame < o.frames; ++frame) {
        s.next_warp_ticks = warps < o.warp_ticks.size() ? o.warp_ticks[warps] : std::uint16_t{0};
        const std::uint16_t before = s.timer_ticks;
        f << s.player_x << ' ' << s.player_y << ' ' << s.camera_col << ' ' << s.camera_row << '\n';
        const systems::Step step = systems::run_frame(s, data, level.map());
        if (step == systems::Step::LevelEnded || step == systems::Step::LifeLost) break;
        if (step == systems::Step::NotWritten) {
            std::fprintf(stderr, "frame %d: stopped at cs:%04x, not written yet\n", frame, s.stopped_at);
            break;
        }
        if (static_cast<std::uint16_t>(s.timer_ticks - before) != 3) ++warps;
    }
    return f ? 0 : 1;
}

// The mixer alone, for the comparison with the original (docs/METHOD.md).
int write_mix_trace(const Options& o, const core::GameFiles& files, const systems::Level& level) {
    const core::ProgramData data = level.data();
    systems::SoundPlayer player(data, files.unpacked("SAMPLE"), files.unpacked("TITUS as packed"));
    std::ifstream events(o.mix_events);
    std::ofstream out(o.mix_trace, std::ios::binary);
    std::string kind;
    while (events >> kind) {
        if (!next_mix_event(events, kind, files, data, player)) continue;
        out.write(reinterpret_cast<const char*>(player.block()), systems::SoundPlayer::kBlockBytes);
        out.write(reinterpret_cast<const char*>(player.variables()), systems::SoundPlayer::kVariablesBytes);
        out.write(reinterpret_cast<const char*>(player.effect_words()), 4);
    }
    return out ? 0 : 1;
}

// The same run as heard: raw 32-bit float stereo at 48 kHz, to measure or to listen to.
int write_mix_audio(const Options& o, const core::GameFiles& files, const systems::Level& level) {
    constexpr int kRate = 48000;
    const core::ProgramData data = level.data();
    systems::SoundPlayer player(data, files.unpacked("SAMPLE"), files.unpacked("TITUS as packed"));
    systems::SoundRenderer renderer(kRate, o.mix_faithful ? systems::SoundRenderer::Quality::Faithful : systems::SoundRenderer::Quality::Hq, 0.5f);
    std::ifstream events(o.mix_events);
    std::ofstream out(o.mix_audio, std::ios::binary);
    std::vector<float> frames;
    std::string kind;
    while (events >> kind) {
        if (!next_mix_event(events, kind, files, data, player)) continue;
        frames.clear();
        renderer.render(player, frames);
        out.write(reinterpret_cast<const char*>(frames.data()), static_cast<std::streamsize>(frames.size() * sizeof(float)));
    }
    return out ? 0 : 1;
}

// A pickup brought to the player, and where it leads: each start of music, for the comparison with the original (docs/METHOD.md).
int write_route_trace(const Options& o, Session& game) {
    constexpr int kFramesBefore = 40;
    constexpr int kPagesAfter = 30;
    constexpr int kMostPages = 100000;
    constexpr std::uint16_t kPickups = 0x8f1d;
    std::ofstream out(o.route_trace, std::ios::binary);
    game.set_music_out([&out](int place, const std::vector<std::uint8_t>&, bool) { out << "M " << place << '\n'; });
    game.start_music();
    int after = 0;
    for (int page = 0; page < kMostPages && after < kPagesAfter && game.next_page(); ++page) {
        if (page == kFramesBefore) {
            core::State& s = game.state();
            const auto entry = static_cast<std::uint16_t>(kPickups + o.route_pickup * 7);
            s.records.set_w(entry, s.player_x);
            s.records.set_w(static_cast<std::uint16_t>(entry + 2), s.player_y);
            s.records.set_w(static_cast<std::uint16_t>(entry + 4), static_cast<std::uint16_t>(o.route_kind));
        }
        if (game.entered_level() >= 0 && !game.in_map()) ++after;
    }
    out << "L " << game.level_index() << ' ' << game.stopped_at() << '\n';
    return out ? 0 : 1;
}

// The title's screens as fast as they go, for the comparison with the original (docs/METHOD.md): one line a place the original's recorded.
// The planes as they'd be shown, or the pixels for a picture of bytes: each to a file in this directory, for gate 2.
int write_screens_dump(const Options& o, const core::GameFiles& files, Session& game, core::Video& video) {
    const auto write = [&o](const char* name, const std::vector<std::uint8_t>& bytes) {
        std::ofstream(o.screens_dump + "/" + name, std::ios::binary).write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));
    };
    const auto page_of_game = [&game] {
        std::vector<std::uint8_t> page;
        game.add_page_to(page);
        return page;
    };
    systems::draw_year_screen(game.state(), game.data(), video, o.year);
    write("year", page_of_game());
    systems::draw_credits(game.state(), game.data(), video);
    write("credits", page_of_game());
    for (const char* name : {"CASTLE", "THEEND"}) {
        const auto& file = files.unpacked(name);
        write(name, std::vector<std::uint8_t>(file.begin() + 0x300, file.begin() + 0x300 + 64000));
    }
    write("big", systems::end_picture(files).pixels);
    return 0;
}

namespace {

// Pages until the title's up, with fire going down and up. Returns -1 if it never comes, or the game stops.
int pages_to_the_title(Session& game) {
    constexpr int kMostPages = 40000;
    constexpr std::uint16_t kSpace = core::place::kKeyTable + 0x39;
    for (int page = 0; page < kMostPages; ++page) {
        game.state().records.set_b(kSpace, page % 40 < 20 ? 0xff : 0);
        if (!game.next_page()) return -1;
        static_cast<void>(game.page());
        if (game.title() != nullptr) return page;
    }
    return -1;
}

}  // namespace

// Each way back to the title that only a window goes through, for a test. It says how each ended, not how long it took.
int write_ends_trace(const Options& o, const core::GameFiles& files) {
    constexpr int kCastleBefore = 7, kFallLevel = 14, kAnotherLevel = 1;
    constexpr std::uint16_t kF1 = core::place::kKeyTable + 0x3b;
    std::ofstream out(o.ends_trace, std::ios::binary);
    const auto run = [&](const char* name, int level_number, const std::function<void(Session&)>& set_up) {
        auto video = std::make_unique<core::Video>();
        systems::Level level = systems::Level::load(files, level_number, *video);
        core::State s = systems::start_of_level(level, o.machine, played_title(), video.get());
        Session game(files, *video, o.machine, std::move(level), std::move(s));
        for (int i = 0; i < 3; ++i) game.next_page();
        set_up(game);
        const int pages = pages_to_the_title(game);
        out << name << ' ' << (pages >= 0 ? "title" : "never") << " lives " << int{game.state().records.b(core::place::kLives)} << " level " << game.level_index() << " stopped " << game.stopped_at() << '\n';
    };
    run("castle", kCastleBefore, [](Session& game) { game.state().records.set_b(core::place::kLevelExit, 1); });
    run("fall", kFallLevel, [](Session& game) { game.state().player_y = 0x7f0; });
    run("over", kAnotherLevel, [](Session& game) {
        game.state().records.set_b(core::place::kLives, 0);
        game.state().records.set_b(kF1, 0xff);
    });
    return 0;
}

int write_screens_trace(const Options& o, Session& game, core::Video& video) {
    std::ofstream out(o.screens_trace, std::ios::binary);
    game.start_at_title();
    std::ifstream keys(o.screens_keys);
    std::string next_keys;
    std::getline(keys, next_keys);
    while (game.title() != nullptr) {
        const systems::TitleSequence* now = game.title();
        if (now->reads_keys() || (!next_keys.empty() && now->at_title_wait())) {
            if (next_keys.empty()) break;
            set_screen_keys(next_keys, game.state());
            next_keys.clear();
            std::getline(keys, next_keys);
        }
        if (!game.next_page()) break;
        if (game.title() != nullptr && game.title()->recorded()) out << screen_line(*game.title(), video);
    }
    if (game.title() == nullptr) trace_past_the_title(game, out);
    return out ? 0 : 1;
}

// --frames pages, as fast as they go, and a picture of the last.
int shoot(const Options& o, Session& game) {
    for (int frame = 0; (o.frames == 0 || frame < o.frames) && game.next_page(); ++frame) {
    }
    return write_shot(o.shot, game.page()) ? 0 : 1;
}

}  // namespace app
