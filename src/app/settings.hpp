// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <map>
#include <string>

namespace app {

// The settings file, a flat JSON object, as text. A malformed one keeps what was read before the fault: it must never stop a game.
using Settings = std::map<std::string, std::string>;

Settings parse_settings(const std::string& text);
std::string settings_path();
// With no file, the panel's style (use_panel_style); with one that names no style, its keys and the panel's beneath them.
Settings load_settings();
// Writes them, whole, so that what the program doesn't know stays. False if it couldn't, or isn't to.
bool save_settings(const Settings& run_settings);
// A run with --no-config neither reads nor writes the file. A replay reads it, for its window and sound, and writes nothing.
void ignore_settings_file();
void keep_settings_file_as_it_is();

// A first run's style, by its panel: Enhanced at xBRF ×2 from 600 lines and four cores, as the handhelds measured to play it inside
// a display frame do (docs/SETTINGS.md); Classic otherwise, at 4:3 on a panel narrower than 16:10, which fills a 640x480 one.
Settings panel_style(int width, int height, int cores);
// Enhanced as a first run has it, the panel's or the first-run box's: xBRF at ×2, widescreen.
Settings enhanced_style();

// A handheld's pad: Olduvai's Nintendo layout, jump and pick on the right button, attack and back on the bottom one, as its
// PortMaster port has them. With --handheld, use_pad_defaults() puts it beneath every load: the file's own keys win.
Settings handheld_pad();
void use_pad_defaults(Settings pad);
// What a setting is when nobody's chosen it: the pad's defaults first, then the built-in ones.
std::string default_of(const std::string& key);
// A style by name, for --profile, Olduvai's names: "dos" is Classic in the game's shape, "hd" is enhanced_style(). Empty for any other.
Settings profile_style(const std::string& name);
// Over the file's for the run. What the player then changes of it is saved as theirs, and the rest never is.
void use_profile(Settings style);
// Set for a played run once the display is known. The style stands until the settings file names one ("enhanced").
void use_panel_style(Settings style);

}  // namespace app
