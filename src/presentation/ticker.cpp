// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "presentation/ticker.hpp"

#include <SDL.h>

namespace presentation {
namespace {

constexpr double kSpinSeconds = 0.0015;  // SDL_Delay oversleeps, so it stops short of the deadline

}  // namespace

double Ticker::now() { return static_cast<double>(SDL_GetPerformanceCounter()) / static_cast<double>(SDL_GetPerformanceFrequency()); }

void Ticker::sleep_until(double when) {
    const double sleep = when - kSpinSeconds - now();
    if (sleep >= 0.001) SDL_Delay(static_cast<Uint32>(sleep * 1000.0));
    while (now() < when) {
    }
}

Ticker::Ticker() : deadline_(now()) {}

double Ticker::due(double seconds) const { return next_deadline(deadline_, now(), seconds); }

void Ticker::wait(double seconds) {
    deadline_ = due(seconds);
    sleep_until(deadline_);
}

}  // namespace presentation
