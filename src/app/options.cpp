// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "app/options.hpp"

#include <array>
#include <cstdio>
#include <cstdlib>

namespace app {
namespace {

bool parse_int(const char* text, char end, int& out, const char** rest) {
    char* stop = nullptr;
    const long value = std::strtol(text, &stop, 10);
    if (stop == text || *stop != end) return false;
    out = static_cast<int>(value);
    *rest = stop + 1;
    return true;
}

bool parse_camera(const char* text, systems::Camera& camera) {
    int col = 0;
    int row = 0;
    int fine = 0;
    if (!parse_int(text, ',', col, &text) || !parse_int(text, ',', row, &text) || !parse_int(text, '\0', fine, &text)) return false;
    camera = {static_cast<std::uint16_t>(col), static_cast<std::uint16_t>(row), static_cast<std::uint8_t>(fine)};
    return true;
}

// Values the title and the machine would give, in the order cs:0214's first pass holds them.
bool parse_demo_start(const char* text, Options& o) {
    std::array<int, 12> v{};
    for (std::size_t i = 0; i < v.size(); ++i) {
        if (!parse_int(text, i + 1 < v.size() ? ',' : '\0', v[i], &text)) return false;
    }
    o.title = from_title_values(v.data());
    o.title.demo = true;
    o.machine = {static_cast<std::uint16_t>(v[10]), static_cast<std::uint8_t>(v[11])};
    return true;
}

void parse_warp_ticks(const char* text, Options& o) {
    for (int ticks = 0; *text != '\0' && parse_int(text, ',', ticks, &text);) o.warp_ticks.push_back(static_cast<std::uint16_t>(ticks));
}

// The flags that take their value as it is. False if it's none of them.
// PICKUP:KIND, the kind in hex.
bool parse_route_take(const std::string& text, Options& o) {
    const std::size_t colon = text.find(':');
    if (colon == std::string::npos) return false;
    char* stop = nullptr;
    const long pickup = std::strtol(text.c_str(), &stop, 10);
    if (stop != text.c_str() + colon || colon == 0) return false;
    const char* kind_text = text.c_str() + colon + 1;
    const long kind = std::strtol(kind_text, &stop, 16);
    if (stop == kind_text || *stop != '\0') return false;
    o.route_pickup = static_cast<int>(pickup);
    o.route_kind = static_cast<int>(kind);
    return true;
}

// The flags that are only a word to keep.
bool parse_word_flag(const std::string& flag, const char* value, Options& o) {
    static const std::array<std::pair<const char*, std::string Options::*>, 13> kWords{{{"--game-dir", &Options::game_dir},
                                                                                       {"--shot", &Options::shot},
                                                                                       {"--demo-trace", &Options::demo_trace},
                                                                                       {"--mix-trace", &Options::mix_trace},
                                                                                       {"--mix-events", &Options::mix_events},
                                                                                       {"--mix-audio", &Options::mix_audio},
                                                                                       {"--screens-trace", &Options::screens_trace},
                                                                                       {"--screens-keys", &Options::screens_keys},
                                                                                       {"--route-trace", &Options::route_trace},
                                                                                       {"--pickup-trace", &Options::pickup_trace},
                                                                                       {"--save-file", &Options::save_file},
                                                                                       {"--over-shot", &Options::over_shot},
                                                                                       {"--loop-hashes", &Options::loop_hashes}}};
    for (const auto& [name, word] : kWords) {
        if (flag == name) {
            o.*word = value;
            return true;
        }
    }
    return false;
}

bool parse_plain_flag(const std::string& flag, const char* value, Options& o) {
    const std::string word = value;
    if (parse_word_flag(flag, value, o)) return true;
    if (flag == "--cheats") {
        o.cheats = word == "on";
        o.cheats_said = true;
        return word == "on" || word == "off";
    }
    if (flag == "--profile") {
        o.profile = word;
        return word == "dos" || word == "hd";
    }
    if (flag == "--route-take") return parse_route_take(value, o);
    if (flag == "--mix-quality") {
        o.mix_faithful = word == "faithful";
        return o.mix_faithful;
    }
    if (flag == "--play") {
        o.play_demo = word == "demo";
        o.play_level = word == "level";
        o.play_game = word == "game";
        return o.play_demo || o.play_level || o.play_game;
    }
    if (flag != "--timedemo" || (word != "demo" && word != "window")) return false;
    o.play_demo = true;
    o.timedemo = true;
    o.timedemo_window = word == "window";
    return true;
}

bool parse_number_flag(const std::string& flag, const char* value, Options& o) {
    const char* rest = nullptr;
    if (flag == "--demo-start") return parse_demo_start(value, o);
    if (flag == "--frames") return parse_int(value, '\0', o.frames, &rest);
    if (flag == "--window") return parse_int(value, 'x', o.window_width, &rest) && parse_int(rest, '\0', o.window_height, &rest);
    if (flag == "--picture-area") return parse_int(value, 'x', o.picture_width, &rest) && parse_int(rest, '\0', o.picture_height, &rest);
    if (flag == "--level") {  // as the player counts them: the stone in the first says 1
        if (!parse_int(value, '\0', o.level, &rest)) return false;
        --o.level;
        return true;
    }
    if (flag == "--camera") return o.map_view = parse_camera(value, o.camera);
    if (flag != "--warp-ticks") return false;
    parse_warp_ticks(value, o);
    return true;
}

bool parse_year_flag(const std::string& flag, const char* value, Options& o) {
    const char* rest = nullptr;
    if (flag == "--year") return parse_int(value, '\0', o.year, &rest);
    if (flag == "--key-script") {
        o.key_script = value;
        return true;
    }
    if (flag == "--at") {
        char* end = nullptr;
        o.at_x = static_cast<int>(std::strtol(value, &end, 0));
        if (*end != ',') return false;
        o.at_y = static_cast<int>(std::strtol(end + 1, &end, 0));
        return *end == '\0';
    }
    if (flag == "--checkpoint") {
        char* end = nullptr;
        o.checkpoint_x = static_cast<int>(std::strtol(value, &end, 0));
        if (*end != ',') return false;
        o.checkpoint_y = static_cast<int>(std::strtol(end + 1, &end, 0));
        return *end == '\0';
    }
    if (flag == "--replay") {
        o.replay = value;
        return true;
    }
    if (flag == "--replay-hashes") {
        o.replay_hashes = value;
        return true;
    }
    if (flag == "--last-shot") {
        o.last_shot = value;
        return true;
    }
    if (flag == "--between-shot") {
        o.between_shot = value;
        return true;
    }
    if (flag == "--record") {
        o.record = value;
        return true;
    }
    if (flag == "--ends-trace") {
        o.ends_trace = value;
        return true;
    }
    if (flag != "--screens-dump") return false;
    o.screens_dump = value;
    return true;
}
// A flag with no value. False if it isn't one.
bool switch_flag(const std::string& flag, Options& o) {
    struct Switch {
        const char* flag;
        bool Options::* which;
    };
    static const std::array<Switch, 10> kSwitches{{{"--no-config", &Options::no_config},
                                                  {"--handheld", &Options::handheld},
                                                  {"--say-waits", &Options::say_waits},
                                                  {"--save-config", &Options::save_config},
                                                  {"--scene-check", &Options::scene_check},
                                                  {"--frame-stats", &Options::frame_stats},
                                                  {"--fullscreen", &Options::fullscreen},
                                                  {"-f", &Options::fullscreen},
                                                  {"--picture-hash", &Options::picture_hash},
                                                  {"--whole-pictures", &Options::whole_pictures}}};
    for (const Switch& s : kSwitches) {
        if (flag != s.flag) continue;
        o.*s.which = true;
        return true;
    }
    return false;
}

}  // namespace

systems::FromTitle from_title_values(const int* v) {
    systems::FromTitle t;
    t.variant = static_cast<std::uint8_t>(v[0]);
    t.lives = static_cast<std::uint8_t>(v[1]);
    t.weapon_reach = static_cast<std::uint8_t>(v[2]);
    t.clock_low = static_cast<std::uint16_t>(v[3]);
    t.clock_high = static_cast<std::uint16_t>(v[4]);
    t.timer_ticks = static_cast<std::uint16_t>(v[5]);
    t.timer_phase = static_cast<std::uint8_t>(v[6]);
    t.demo_position = static_cast<std::uint16_t>(v[7]);
    t.demo_bits = static_cast<std::uint8_t>(v[8]);
    t.demo_hold = static_cast<std::uint8_t>(v[9]);
    return t;
}

bool parse_options(int argc, char** argv, Options& o) {
    if (argc == 2 && std::string(argv[1]) == "--version") {
        o.show_version = true;
        return true;
    }
    for (int i = 1; i < argc; ++i) {
        const std::string flag = argv[i];
        if (switch_flag(flag, o)) continue;
        if (i + 1 >= argc) return false;
        ++i;
        if (!parse_plain_flag(flag, argv[i], o) && !parse_number_flag(flag, argv[i], o) && !parse_year_flag(flag, argv[i], o)) return false;
    }
    return systems::Level::exists(o.level);
}

void print_usage() {
    std::fprintf(stderr, "usage: laetoli --game-dir PATH [-f] [--window WxH] [--level 1-16] [--camera COL,ROW,FINE] [--shot FILE] [--play game|demo|level] [--timedemo demo|window [--picture-hash] [--whole-pictures]] [--profile dos|hd] [--cheats on|off] [--handheld] [--no-config] [--save-config] [--frame-stats] [--demo-trace FILE --demo-start VALUES --warp-ticks LIST --frames N]\n");
}

}  // namespace app
