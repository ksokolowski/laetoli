// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstdint>
#include <utility>
#include <vector>

#include "presentation/picture.hpp"

namespace presentation {

// The game's still picture: its colour indices and palette, and the cache whose last() is the upscaled picture given with it, or
// null for one that has none.
struct StillPicture {
    const std::uint8_t* pixels;
    int width;
    int height;
    const std::vector<std::uint8_t>* palette;
    const StyledCache* shown;
};

// A still picture in the middle of a wider or taller one. Each side, and above and below, is its edge's colour where that edge is
// one colour throughout, as the picture's own background goes on, and all four are where the left and right edges are the same
// one colour; otherwise the picture enlarged to cover, blurred and darkened, so nothing in it shows again recognisably.
class SideFill {
public:
    // `upscaled` is `still` as shown, a whole number of times larger, with whatever is drawn over it; `width` is the result's, in
    // shown pixels, and `height` its height. What's round the picture is kept while the picture and the sizes are the same.
    const Picture& fill(const StillPicture& still, const Picture& upscaled, int width, int height);
    const Picture& last() const { return out_; }
    // What of last() changed since this was last asked, for a texture that holds it as it was then: during a fade, the middle's
    // changed rows and the sides.
    PictureChange take_changed() { return std::exchange(changed_, PictureChange{}); }

private:
    void make_sides(int shown_width, int shown_height, int width, int height);

    std::vector<std::uint8_t> pixels_;
    std::vector<std::uint8_t> palette_;
    Picture game_;
    int shown_width_ = 0;
    int shown_height_ = 0;
    const StyledCache* shown_from_ = nullptr;  // what's in the middle of out_: that cache's last() at shown_version_, if it's one's
    std::uint64_t shown_version_ = 0;
    Picture out_;
    PictureChange changed_;
    std::vector<std::uint16_t> across_;  // the cover's rows across the result, kept so a fade's step doesn't allocate them
};

// The blurred fill's grain: a cover pixel is this many game pixels each way, blurred over about ten, so finer shows nothing more.
constexpr int kCoverStep = 4;

// Columns [first, end) of a picture.
struct ColumnSpan {
    int first;
    int end;
};

// The blurred fill for `width` by `height` game pixels: `game` enlarged to cover them, centred, a pixel each `kCoverStep` each way,
// blurred and darkened.
Picture blurred_cover(const Picture& game, int width, int height);
// The same, only its columns in `columns`, the rest black.
Picture blurred_cover(const Picture& game, int width, int height, const std::vector<ColumnSpan>& columns);

}  // namespace presentation
