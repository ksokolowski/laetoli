// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "presentation/hd_text.hpp"
#include "presentation/picture.hpp"
#include "systems/scene_layers.hpp"

namespace presentation {

// The words and scores that rise from where something happened (cs:8875's effects), drawn again in the bar's face. Their colours are
// the sprite's own, which are indices into the level's palette, so they differ by level as the sprites do.

// Whether a sprite's record is one of the effect slots, ds:5450 on.
bool in_effect_slot(std::uint16_t slot);

// The frames that are words or scores.
const std::vector<std::uint16_t>& banner_frames();

// One of a banner's characters: the box its fill takes in the sprite, what it says, and the colours of its top third, its middle and
// its bottom row as the sprite's indices.
struct BannerGlyph {
    int left = 0;
    int top = 0;
    int width = 0;
    int height = 0;
    char says = ' ';
    std::uint8_t top_colour = 0;
    std::uint8_t middle_colour = 0;
    std::uint8_t bottom_colour = 0;
};

struct BannerLayout {
    std::vector<BannerGlyph> glyphs;
    int ring = -1;     // 100.000's: the colour round each digit, between two edges
    int keep_to = -1;  // the 1UP's: the face's last column, which stays the sprite
};

// What an effect's frame says, laid out from its picture. Nothing if the frame isn't a word or a score, or its picture doesn't split
// into as many characters as it says.
std::optional<BannerLayout> banner_layout(std::uint16_t frame, const systems::LayerImage& image);

// The banner in the face over a clear picture the sprite's size times `scale`, every edge before any fill. `sprite` is the sprite as
// upscaled, of which only the 1UP's face is kept.
Picture banner_picture(const BannerLayout& layout, const systems::LayerImage& image, const Picture& sprite, int scale, const std::vector<std::uint8_t>& palette, const HdText& face);

}  // namespace presentation
