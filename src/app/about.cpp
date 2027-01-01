// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "app/about.hpp"

#include <SDL.h>

#include "core/build_id.hpp"

namespace app {

std::vector<std::string> about_lines() {
    SDL_version sdl{};
    SDL_GetVersion(&sdl);
    const std::string build = core::build_id();
    return {std::string("Laetoli ") + core::version(),
            build.substr(0, build.find(',')),
            std::string(SDL_GetPlatform()) + ", SDL " + std::to_string(sdl.major) + "." + std::to_string(sdl.minor) + "." + std::to_string(sdl.patch),
            "",
            "Copyright (C) 2026",
            "Krzysztof Sokolowski",
            "Licence GPL-3.0-or-later",
            "",
            "Plays the game from your own copy.",
            "None of the game is included."};
}

}  // namespace app
