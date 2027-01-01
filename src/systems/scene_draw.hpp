// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstdint>

#include "core/program_data.hpp"
#include "core/video.hpp"

namespace systems {

// The scene of the page at `page` drawn back into `copy`, a copy of the video memory it came from, with the drawing's own routines.
// False if that page has no scene.
bool draw_scene(core::Video& copy, const core::ProgramData& data, std::uint16_t page);

// The back copy's cells drawn into vram, as cs:3b88 drew them.
void draw_scene_cells(const core::SceneCells& cells, const core::ProgramData& data, core::Planar& vram);

// Where the page drawn back first differs from the real one, as a byte of a plane, or -1 if it's the same. -2 if it has no scene.
int scene_differs(const core::Video& real, const core::ProgramData& data, std::uint16_t page);

}  // namespace systems
