// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

#include "app/key_log.hpp"
#include "app/session.hpp"
#include "presentation/menu/menu_draw.hpp"

namespace app {

// The faces a run's menus and hints draw with. Enhanced loads the bundled HD faces and draws at the picture's scale; Classic, and a
// missing font, stay on the page's own.
struct PlayText {
    const presentation::HdText* body = nullptr;
    const presentation::HdText* display = nullptr;
    const presentation::HdText* bar = nullptr;  // the status bar's face, if it loaded
    int scale = 1;
    int width = 320;
    int height = 200;

    bool hd() const { return body != nullptr && body->ok() && display != nullptr && display->ok() && scale > 1; }
};

// What's over the page drawn again for a picture whose game view has its top left at this world pixel, as a smooth move puts it.
using OverAt = std::function<const presentation::MenuCanvas*(int view_x, int view_y)>;

// What differs between a window and a replay. Everything else is the same loop, so that a replay's pages are a run's.
struct PlayHooks {
    // The page, with what's drawn over it, if anything is, and the pass it belongs to.
    std::function<void(const presentation::MenuCanvas*, std::uint32_t step)> show;
    std::function<void(double seconds)> wait;
    // Before each show: how to draw what's over that page again where a picture puts the view, or nothing if it doesn't move with it.
    std::function<void(OverAt)> follow;
    // The keys since the last call, as the game's bound to them or, by_place, as they sit on the keyboard. False once the player's left, by the window.
    std::function<bool(std::vector<std::uint8_t>& codes, bool by_place)> poll;
    // What the keyboard typed as text since the last poll, while the menu's editor asks for it. None is needed.
    std::function<std::string()> typed;
    // A pad's button for a menu's row: asked for while one waits, and the name of the one pressed since, or nothing. None is needed.
    std::function<std::string(bool wanted)> pad_button;
    GameMenu::Hooks menu;
    PlayText text;
    bool notes = false;  // a word on the page for what a key did out of sight, as a save: a window's, for a player
};

enum class PlayEnd { Left, Stopped };

// Runs the game till one of those, keeping every key in log. Keys that aren't the game's stop before it, and a menu's are kept only as what it did.
PlayEnd run_play(Session& game, const PlayHooks& hooks, KeyLog& log);

}  // namespace app
