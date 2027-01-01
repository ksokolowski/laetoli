// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "presentation/picture.hpp"

namespace presentation {

// The second colour's share of 256 in a mix: a pixel's projection `along` the pair over the pair's `length`, both dot products,
// times 256, rounded down and held to 0 .. 255; 0 where the two are one colour.
int mix_share(long along, long length);

// An upscaled picture's pixels as the game's colours they're made of, so it's drawn again in other colours with nothing upscaled:
// a fade's steps are the same picture in the step's colours. Each pixel is one colour of the game pixels round where it came from,
// or two of them blended, as the scalers make them; found once, then each drawing is two look-ups and a blend a channel.
class Recolouring {
public:
    // `upscaled` is `pixels` (`width` by `height`, colour indices) upscaled in `palette`, a whole number of times larger.
    void make(const Picture& upscaled, const std::uint8_t* pixels, int width, int height, const std::vector<std::uint8_t>& palette);
    // Whether `palette` keeps apart every colour the picture uses that `make`'s palette did: entries one colour there and two here
    // can't be told apart in its pixels, beyond a fade's pass between them.
    bool keeps_apart(const std::vector<std::uint8_t>& palette) const;
    // The picture in `palette`'s colours, as the colour look draws them, into `out`. If `out` holds this one's last drawing, only the
    // pixels whose colour changes are written, and `changed`, if given, takes their rows; otherwise all are, and all rows.
    void draw(const std::vector<std::uint8_t>& palette, Picture& out, PictureRows* changed = nullptr);
    // What draw last went into has been changed by something else.
    void forget_drawn() { drawn_into_ = nullptr; }

private:
    void find_used(const std::uint8_t* pixels, std::size_t count, std::uint8_t mask, const std::array<std::array<int, 3>, 256>& rgb);

    struct Of {
        std::uint8_t first;
        std::uint8_t second;
        std::uint8_t share;  // of 256, the second's
    };

    void list_mixes();
    std::vector<std::uint32_t> mix_colours(const std::array<std::array<int, 3>, 256>& rgb) const;
    void draw_moved(const std::vector<std::uint32_t>& colour, Picture& out, PictureRows* changed) const;

    std::vector<Of> of_;                // each pixel's, until listed
    std::vector<Of> mixes_;             // the picture's mixes, each once
    std::vector<std::uint16_t> index_;  // each pixel's in mixes_
    int width_ = 0;
    int height_ = 0;
    const Picture* drawn_into_ = nullptr;       // what the last drawing went into, while it holds it
    std::vector<std::uint32_t> drawn_colour_;  // each mix's colour then
    std::vector<std::uint8_t> used_;    // the entries the picture uses
    std::vector<std::uint8_t> leader_;  // for each used entry, the first used entry of its colour in make's palette
};

}  // namespace presentation
