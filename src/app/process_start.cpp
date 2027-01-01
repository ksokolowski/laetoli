// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "app/process_start.hpp"

#include <SDL.h>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

#include <cstdio>

namespace app {

void start_process() {
#ifdef _WIN32
    _setmode(_fileno(stdout), _O_BINARY);  // Windows' C library would turn each "\n" into "\r\n"
#endif
    SDL_SetMainReady();  // with SDL_MAIN_HANDLED, so that SDL.h doesn't rename main() for SDL2main
}

}  // namespace app
