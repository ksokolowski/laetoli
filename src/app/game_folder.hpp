// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <string>

#include "app/options.hpp"

namespace app {

// Where the game's files are: the folder asked for, or the settings', or here, or an install found where one's usual.
// A folder asked for is never passed over, even a wrong one. With none, a double-clicked program asks once, on screen, and keeps the answer.
// Empty if there's nothing to play: it's said why.
std::string find_game_folder(const Options& o);

// Why the game stopped, on stderr, and on screen too where nobody's at a terminal to read it. Returns 1, the exit code.
// Allocates nothing, so it can say why from a catch.
int say_why_it_stopped(const char* lead, const char* what) noexcept;

// A run that fills the screen, as a handheld's launcher starts it, has nobody at a terminal either: what stops it is said on screen.
void plays_full_screen(bool on);

}  // namespace app
