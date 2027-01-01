// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <array>
#include <cstdint>
#include <string>

#include "presentation/input/binding_slots.hpp"

namespace presentation {

// What a player does, and what it is to the game. Every device binds to an action, never to a key of the game's: the keyboard by
// the names in a key_* setting, a pad by the buttons in a pad_* one. Each slot of an action sends one of the codes the original's
// cs:0ea4 reads for it, so that two keys of one action can be held and released apart. Pure, with no SDL. The keyboard's defaults
// are the original's own keys, by their place on the keyboard; the pad's are SDL's button names, by position.
enum class Action : std::uint8_t { Left, Right, Up, Down, Jump, Attack, Centre, Pause, GiveUp, EndGame, Menu, GameKey, Cheats, Report, Quicksave, Quickload, Confirm, Back, Modifier };

// When a pad's button does its action. Its d-pad and stick are the four directions always, and aren't bound.
enum class PadIn : std::uint8_t {
    Never,
    Play,          // with no menu up
    PlayModified,  // and the modifier held: the shortcuts
    Menu,          // with one up
    Both,
    Held,          // the modifier itself, which sends nothing
};

struct ActionKeys {
    Action action = Action::GameKey;
    const char* setting = nullptr;  // nullptr: not the player's to change
    const char* defaults = "";
    std::array<std::uint8_t, kBindingSlots> codes{};
    const char* pad_setting = nullptr;
    const char* pad_defaults = "";
    PadIn pad = PadIn::Never;
};

inline constexpr std::array<ActionKeys, 21> kActionKeys{{
    {Action::Left, "key_left", "Left,L", {0x4b, 0x26}},
    {Action::Right, "key_right", "Right,;", {0x4d, 0x27}},
    {Action::Up, "key_up", "Up,Q", {0x48, 0x10}},
    {Action::Down, "key_down", "Down,A", {0x50, 0x1e}},
    {Action::Jump, nullptr, "", {0x10, 0x10}, "pad_jump", "a", PadIn::Play},  // up's second key, so it and the d-pad's up are held apart
    {Action::Attack, "key_attack", "Space,Return", {0x39, 0x1c}, "pad_attack", "x", PadIn::Play},
    {Action::Centre, "key_centre", "Keypad 5", {0x4c, 0x4c}},
    {Action::Pause, "key_pause", "P", {0x19, 0x19}, "pad_pause", "", PadIn::Play},  // cs:6294
    {Action::GiveUp, "key_give_up", "F1", {0x3b, 0x3b}},     // cs:5864: a life
    {Action::EndGame, "key_end_game", "F2", {0x3c, 0x3c}},    // cs:587c
    {Action::Menu, "key_quit", "Escape", {0x01, 0x01}, "pad_menu", "start", PadIn::Both},  // cs:1850; in a menu it goes back
    {Action::GameKey, nullptr, "Left Ctrl,Right Ctrl", {0x1d, 0x1d}},  // cs:247b's three keys
    {Action::GameKey, nullptr, "Left Alt,Right Alt", {0x38, 0x38}},
    {Action::GameKey, nullptr, "W", {0x11, 0x11}},
    {Action::Cheats, "key_cheats", "F7", {0x7c, 0x7c}, "pad_cheats", "y", PadIn::PlayModified},  // opens the cheats, with them on: not the game's
    {Action::Report, "key_report", "F5", {0x75, 0x75}, "pad_report", "x", PadIn::PlayModified},  // writes a bug report: not the game's either
    {Action::Quicksave, "key_quicksave", "F6", {0x6e, 0x6e}, "pad_quicksave", "rightshoulder", PadIn::PlayModified},  // ours too: the level kept, to come back to
    {Action::Quickload, "key_quickload", "F9", {0x6f, 0x6f}, "pad_quickload", "leftshoulder", PadIn::PlayModified},
    {Action::Confirm, nullptr, "", {0x1c, 0x1c}, "pad_confirm", "a", PadIn::Menu},  // the menus' own keys are by place, and fixed
    {Action::Back, nullptr, "", {0x01, 0x01}, "pad_back", "b", PadIn::Menu},
    {Action::Modifier, nullptr, "", {0, 0}, "pad_modifier", "back", PadIn::Held},  // with Start it's the firmware's, which quits
}};

inline constexpr const ActionKeys& keys_of(Action action) {
    for (const ActionKeys& row : kActionKeys) {
        if (row.action == action) return row;
    }
    return kActionKeys[0];
}

// A key that can't be itself, as it's moved off an action or has no code of its own: still a key to what waits for one, and nothing the game reads in its table, as cs:247b's search stops before it.
inline constexpr std::uint8_t kNoAction = 0x7f;

// What the cheats do, in a log. They aren't the game's, so they stop before it, whether cheats are on or off. Older logs have the level changes from when they had keys, and god mode as one code that turned it on or off.
inline constexpr std::uint8_t kCheatGod = 0x70, kCheatRefill = 0x71, kCheatNextLevel = 0x72, kCheatPreviousLevel = 0x73, kCheatBeatBoss = 0x74, kReport = 0x75;
// What a menu did, in the log in place of how it got there.
inline constexpr std::uint8_t kMenuToTitle = 0x76, kMenuRestart = 0x77;
inline constexpr std::uint8_t kMenuStartBeginner = 0x78, kMenuStartExpert = 0x79, kMenuWarp = 0x7a, kMenuSpawn = 0x7b;  // each followed by which: a level, or a place in kCheatPickups
inline constexpr std::uint8_t kMenuFirst = kMenuToTitle, kMenuLast = kMenuSpawn;
inline constexpr std::uint8_t kOpenCheats = 0x7c;
// The level kept as it is, and gone back to: in a log as they're asked for, so a replay keeps and goes back at the same pages.
inline constexpr std::uint8_t kQuicksave = 0x6e, kQuickload = 0x6f;
// A cheat set from the menu, followed by which: god mode's level, endless lives off or on, or the lights switched.
inline constexpr std::uint8_t kMenuCheat = 0x7d;
inline constexpr std::uint8_t kCheatGodOff = 0, kCheatGodNoDamage = 1, kCheatGodUntouchable = 2, kCheatLivesCounted = 3, kCheatLivesEndless = 4, kCheatLights = 5, kCheatFinish = 6;

}  // namespace presentation
