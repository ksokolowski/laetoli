// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "app/play_fonts.hpp"

#include <SDL.h>

#include <string>

namespace app {
namespace {

std::string base_path() {
    char* path = SDL_GetBasePath();
    std::string found = path != nullptr ? path : "";
    SDL_free(path);
    return found;
}

}  // namespace

void PlayFonts::load() {
    const std::string base = base_path();
    // One family for all our text, the nearest to the bar's own glyphs by shape and open counters: Bold for the bar and the
    // headers, Regular for the rows, near Olduvai's light menu face in weight.
    const std::string bold = presentation::find_font(base, "Goldman-Bold.ttf");
    body.load(presentation::find_font(base, "Goldman-Regular.ttf"));
    display.load(bold);
}

}  // namespace app
