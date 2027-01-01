// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include "app/options.hpp"
#include "app/session.hpp"
#include "core/game_files.hpp"
#include "core/planar.hpp"
#include "core/video.hpp"
#include "systems/level.hpp"

namespace app {

// What the comparison with the original and the tools ask for (docs/METHOD.md): none of these is for playing.
bool write_shot(const std::string& path, const core::IndexedFrame& frame);
int write_demo_trace(const Options& o, systems::Level& level);
int write_mix_trace(const Options& o, const core::GameFiles& files, const systems::Level& level);
int write_mix_audio(const Options& o, const core::GameFiles& files, const systems::Level& level);
int write_route_trace(const Options& o, Session& game);
int write_screens_trace(const Options& o, Session& game, core::Video& video);
int write_ends_trace(const Options& o, const core::GameFiles& files);
// The end's screens and the year's, for gate 2.
int write_screens_dump(const Options& o, const core::GameFiles& files, Session& game, core::Video& video);
// --frames pages, as fast as they go, and a picture of the last.
int shoot(const Options& o, Session& game);

}  // namespace app
