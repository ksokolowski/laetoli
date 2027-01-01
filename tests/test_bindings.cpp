// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include <doctest.h>

#include <cstdlib>
#include <filesystem>
#include <string>

#include "app/settings.hpp"
#include "presentation/input/action_map.hpp"
#include "presentation/input/actions.hpp"
#include "presentation/menu/menu_keys.hpp"
#include "set_env.hpp"

using app::Settings;
using presentation::KeyBindings;
using presentation::kNoAction;

TEST_CASE("the defaults are the original's own keys") {
    const KeyBindings keys({});
    CHECK(keys.code_of(SDL_SCANCODE_UP) == 0x48);
    CHECK(keys.code_of(SDL_SCANCODE_Q) == 0x10);
    CHECK(keys.code_of(SDL_SCANCODE_SEMICOLON) == 0x27);
    CHECK(keys.code_of(SDL_SCANCODE_SPACE) == 0x39);
    CHECK(keys.code_of(SDL_SCANCODE_ESCAPE) == 0x01);
}

TEST_CASE("a setting takes an action's keys over, and its old ones stop being it") {
    const KeyBindings keys(Settings{{"key_up", "W,I"}});
    CHECK(keys.code_of(SDL_SCANCODE_W) == 0x48);
    CHECK(keys.code_of(SDL_SCANCODE_I) == 0x10);
    CHECK(keys.code_of(SDL_SCANCODE_UP) == kNoAction);
    CHECK(keys.code_of(SDL_SCANCODE_Q) == kNoAction);
}

TEST_CASE("a setting with no real key keeps the defaults") {
    const KeyBindings keys(Settings{{"key_up", "NotAKey"}});
    CHECK(keys.code_of(SDL_SCANCODE_UP) == 0x48);
}

TEST_CASE("the first action to claim a key keeps it") {
    const KeyBindings keys(Settings{{"key_left", "Space"}});
    CHECK(keys.code_of(SDL_SCANCODE_SPACE) == 0x4b);
}

TEST_CASE("settings are read as flat JSON, and a fault keeps what came before") {
    const app::Settings s = app::parse_settings("{ \"key_up\": \"W,I\", \"n\": 3, \"q\": \"a\\\"b\", \"broken\" 1 }");
    CHECK(s.at("key_up") == "W,I");
    CHECK(s.at("n") == "3");
    CHECK(s.at("q") == "a\"b");
    CHECK(s.count("broken") == 0);
    CHECK(app::parse_settings("not json").empty());
}

TEST_CASE("settings: what's written reads back the same, whatever's in it") {
    const std::string dir = "settings_test_config";
    set_env("XDG_CONFIG_HOME", dir.c_str());
    const app::Settings settings{{"plain", "word"}, {"number", "95"}, {"truth", "true"}, {"quote", "a \"b\" c"}, {"path", "C:\\games\\x"}, {"line", "one\ntwo"}, {"empty", ""}};
    REQUIRE(app::save_settings(settings));
    CHECK(app::load_settings() == settings);
    std::filesystem::remove_all(dir);
}

TEST_CASE("every key the menu can name is one SDL knows, under that name") {
    for (const presentation::PlacedKey& key : presentation::kPlacedKeys) {
        const SDL_Scancode code = SDL_GetScancodeFromName(key.name);
        CHECK_MESSAGE(code != SDL_SCANCODE_UNKNOWN, key.name);
        CHECK(std::string(SDL_GetScancodeName(code)) == key.name);
    }
}

TEST_CASE("a key that's no action is still itself, for what reads it: the title's 1 and 2, and a code's letters") {
    const KeyBindings keys({});
    CHECK(keys.code_of(SDL_SCANCODE_1) == 0x02);
    CHECK(keys.code_of(SDL_SCANCODE_2) == 0x03);
    CHECK(keys.code_of(SDL_SCANCODE_0) == 0x0b);
    CHECK(keys.code_of(SDL_SCANCODE_D) == 0x20);
    CHECK(keys.code_of(SDL_SCANCODE_F3) == 0x3d);
    CHECK(keys.code_of(SDL_SCANCODE_A) == 0x1e);  // bound, and the same
}

TEST_CASE("a key moved off an action doesn't still do it") {
    const KeyBindings keys(Settings{{"key_left", "J"}});
    CHECK(keys.code_of(SDL_SCANCODE_J) == 0x4b);
    CHECK(keys.code_of(SDL_SCANCODE_L) == kNoAction);  // 0x26 would still go left
    CHECK(keys.code_of(SDL_SCANCODE_LEFT) == kNoAction);
}

TEST_CASE("a key with a code of ours is no action: those aren't the keyboard's") {
    const KeyBindings keys({});
    CHECK(keys.code_of(SDL_SCANCODE_KP_PERIOD) == kNoAction);
    CHECK(keys.code_of(SDL_SCANCODE_RALT) == 0x38);  // bound, cs:247b's
}

TEST_CASE("settings: a key this version doesn't know, and a value it can't use, are kept as they were") {
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "laetoli_settings_kept";
    std::filesystem::remove_all(dir);
    set_env("XDG_CONFIG_HOME", dir.string().c_str());
    const app::Settings read = app::parse_settings(R"({"from_a_later_version": "yes", "render_scale": "banana", "stereo": 60})");
    CHECK(read.at("from_a_later_version") == "yes");
    CHECK(read.at("render_scale") == "banana");
    REQUIRE(app::save_settings(read));
    CHECK(app::load_settings() == read);
    std::filesystem::remove_all(dir);
}

// A Windows user named Łukasz, and every Polish letter by the pangram: APPDATA in UTF-8, read and written through the narrow calls,
// as packaging/windows/laetoli.manifest makes them on Windows. Elsewhere the same folder by XDG_CONFIG_HOME.
TEST_CASE("settings: a folder with letters past ASCII and a space is written and read back") {
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / std::filesystem::u8path("laetoli Łukasz Zażółć Gęślą Jaźń");
    std::filesystem::remove_all(dir);
#ifdef _WIN32
    set_env("XDG_CONFIG_HOME", "");
    set_env("APPDATA", dir.u8string().c_str());
#else
    set_env("XDG_CONFIG_HOME", dir.u8string().c_str());
#endif
    const app::Settings wrote = app::parse_settings(R"({"game_dir": "C:\\Users\\Łukasz\\GOG Games\\game", "stereo": 60})");
    REQUIRE(app::save_settings(wrote));
    CHECK(std::filesystem::exists(dir / "laetoli" / "play.json"));
    CHECK(app::load_settings() == wrote);
    std::filesystem::remove_all(dir);
}

// The style a first run takes from its panel, measured on the handhelds (the performance plan's series): Enhanced at xBRF ×2 from
// 600 lines and four cores, as the A12 and the TrimUI play it inside a display frame; Classic below.
TEST_CASE("settings: the panel picks the style until the player does") {
    CHECK(app::panel_style(854, 480, 4).empty());
    CHECK(app::panel_style(1024, 600, 2).empty());
    const app::Settings tall = app::panel_style(1024, 600, 4);
    CHECK(tall.at("enhanced") == "true");
    CHECK(tall.at("hd_profile") == "xbrf");
    CHECK(tall.at("render_scale") == "2");
    CHECK(tall.at("aspect") == "widescreen");  // the screen filled from the map, no bars
    CHECK(app::panel_style(1280, 720, 4) == tall);
    CHECK(app::panel_style(3840, 2160, 16) == tall);
    CHECK(app::panel_style(720, 720, 4) == tall);  // widescreen fills a square from the map
    // Classic on a panel narrower than 16:10 fills it at 4:3, as Olduvai's auto does: a 640x480 one exactly.
    const app::Settings narrow{{"aspect", "4:3"}};
    CHECK(app::panel_style(640, 480, 4) == narrow);
    CHECK(app::panel_style(720, 720, 2) == narrow);
    CHECK(app::panel_style(800, 600, 2) == narrow);

    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "laetoli_panel_style";
    std::filesystem::remove_all(dir);
    set_env("XDG_CONFIG_HOME", dir.string().c_str());
#ifdef _WIN32
    set_env("APPDATA", dir.string().c_str());
#endif
    app::use_panel_style(tall);
    CHECK(app::load_settings() == tall);  // no play.json
    REQUIRE(app::save_settings({{"game_dir", "/games/here"}}));  // what the first run's folder picker writes
    CHECK(app::load_settings().at("enhanced") == "true");
    REQUIRE(app::save_settings({{"enhanced", "false"}}));  // the player chose Classic
    CHECK(app::load_settings() == app::Settings{{"enhanced", "false"}});
    REQUIRE(app::save_settings({{"enhanced", "true"}, {"hd_profile", "omniscale"}}));
    CHECK(app::load_settings().at("hd_profile") == "omniscale");
    app::use_panel_style({});
    std::filesystem::remove_all(dir);
}

// A handheld's launcher says so (--handheld), and its pad starts in Olduvai's Nintendo layout, beneath what play.json says.
TEST_CASE("settings: a handheld's pad layout is the default, and the player's own wins") {
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "laetoli_pad_defaults";
    std::filesystem::remove_all(dir);
    set_env("XDG_CONFIG_HOME", dir.string().c_str());
#ifdef _WIN32
    set_env("APPDATA", dir.string().c_str());
#endif
    app::use_pad_defaults(app::handheld_pad());
    CHECK(app::load_settings().at("pad_jump") == "b");
    CHECK(app::load_settings().at("pad_attack") == "a");
    CHECK(app::default_of("pad_back") == "a");
    REQUIRE(app::save_settings({{"pad_jump", "x"}}));
    CHECK(app::load_settings().at("pad_jump") == "x");
    CHECK(app::load_settings().at("pad_attack") == "a");
    app::use_pad_defaults({});
    CHECK(app::default_of("pad_back") == "b");
    std::filesystem::remove_all(dir);
}

// --profile is for the run: what the player changes in it is written, and what it set itself never is.
TEST_CASE("settings: a profile is over play.json for the run, and isn't written to it") {
    const std::filesystem::path dir = std::filesystem::temp_directory_path() / "laetoli_profile";
    std::filesystem::remove_all(dir);
    set_env("XDG_CONFIG_HOME", dir.string().c_str());
#ifdef _WIN32
    set_env("APPDATA", dir.string().c_str());
#endif
    const app::Settings own{{"aspect", "widescreen"}, {"enhanced", "true"}, {"hd_profile", "omniscale"}, {"render_scale", "6"}, {"stereo", "60"}};
    const auto written = [] {  // what a run with no profile reads
        app::use_profile({});
        return app::load_settings();
    };
    REQUIRE(app::save_settings(own));

    app::use_profile(app::profile_style("dos"));
    app::Settings run = app::load_settings();
    CHECK(run.at("enhanced") == "false");
    CHECK(run.at("aspect") == "keep");
    CHECK(run.at("stereo") == "60");
    run["stereo"] = "70";
    REQUIRE(app::save_settings(run));
    CHECK(app::load_settings().at("enhanced") == "false");  // still on
    app::Settings want = own;
    want["stereo"] = "70";
    CHECK(written() == want);

    // The style chosen in the menu during the run is the player's, there and back.
    app::use_profile(app::profile_style("hd"));
    run = app::load_settings();
    CHECK(run.at("hd_profile") == "xbrf");
    CHECK(run.at("render_scale") == "2");
    run["enhanced"] = "false";
    REQUIRE(app::save_settings(run));
    CHECK(app::load_settings().at("enhanced") == "false");
    run["enhanced"] = "true";
    REQUIRE(app::save_settings(run));
    CHECK(written() == want);
    app::use_profile(app::profile_style("hd"));
    run["enhanced"] = "false";
    REQUIRE(app::save_settings(run));
    want["enhanced"] = "false";
    CHECK(written() == want);

    // With nothing in the file, nothing of the profile's is put there.
    std::filesystem::remove_all(dir);
    app::use_profile(app::profile_style("dos"));
    run = app::load_settings();
    run["stereo"] = "70";
    REQUIRE(app::save_settings(run));
    CHECK(written() == app::Settings{{"stereo", "70"}});
    std::filesystem::remove_all(dir);
}
