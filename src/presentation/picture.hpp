// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "core/planar.hpp"
#include "presentation/colour_look.hpp"

namespace presentation {

// Classic or Enhanced, as the settings enhanced, hd_profile and render_scale say. Olduvai's names, and its defaults.
// The screen's shape a page is shown as: the game's own, 320 by 200 with square pixels; a 4:3 screen's, as the original's CRT showed
// it, each pixel 1.2 times as tall as wide; or the window's, filled. Widescreen in Enhanced fills the window from the map instead.
enum class Shape { Keep, FourThree, Stretch };

struct PictureStyle {
    bool enhanced = false;
    std::string profile = "omniscale";
    int scale = 4;
    Shape shape = Shape::Keep;  // where a picture is put, not what it is
    bool wide = false;  // widescreen: the map either side of the view, as the window's shape allows; it doesn't change a picture's parts
    bool smooth = true;  // smooth motion between a level's pages; it doesn't change a picture, so a cache needn't know it
    bool spawn_by_picture = false;  // widescreen's spawn: enemies come in by the whole picture, as blues' bigger screen does. It changes the game
    ColourLook look;  // how its colours are drawn, Enhanced's only
    std::string backdrop_fill = "recipes";  // how Enhanced fills past the backdrop: chosen with the layers, so a cache needn't know it

    // A picture made from this style depends on its scaler, not on where it's put or what the game does with it.
    bool operator==(const PictureStyle& other) const { return enhanced == other.enhanced && profile == other.profile && scale == other.scale && look == other.look; }
};

PictureStyle picture_style(const std::map<std::string, std::string>& settings);

// A picture in RGBA, as the window takes it.
struct Picture {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> rgba;
};

// Rows of a picture, [top, bottom): none if empty.
struct PictureRows {
    int top = 0;
    int bottom = 0;
    bool empty() const { return top >= bottom; }
    void include(int from, int to) {
        if (from >= to) return;
        top = empty() ? from : std::min(top, from);
        bottom = std::max(bottom, to);
    }
};

// What of a picture changed: a span of its rows across it, and a frame round its middle, `across` columns at either side and
// `down` rows above and below. A picture with sides round it changes them all at once, a narrow strip on every row.
struct PictureChange {
    PictureRows rows;
    int across = 0;
    int down = 0;
    void include(const PictureChange& other) {
        rows.include(other.rows.top, other.rows.bottom);
        across = std::max(across, other.across);
        down = std::max(down, other.down);
    }
};

// A part of a picture, in its pixels.
struct PictureRect {
    int x;
    int y;
    int width;
    int height;
};

// The parts `change` covers of a picture `width` by `height`, none empty; they may overlap.
std::vector<PictureRect> changed_rects(const PictureChange& change, int width, int height);

// A page in its colours: 6 bits each, as the DAC holds them. A palette of 16 reads 4 bits a pixel, a level's planes.
// The style, and Enhanced's colours made in its look from now on (set_colour_look), as a window's style is when it's set.
PictureStyle use_picture_style(const std::map<std::string, std::string>& settings);

Picture picture_of(const std::uint8_t* pixels, int width, int height, const std::vector<std::uint8_t>& palette);
inline Picture picture_of(const core::IndexedFrame& frame, const std::vector<std::uint8_t>& palette) {
    return picture_of(frame.pixels.data(), core::IndexedFrame::kWidth, core::IndexedFrame::kHeight, palette);
}

// The style's upscale of it. Classic gives it back as it is. A scale the profile has no scaler for comes down to its largest.
Picture styled(Picture picture, const PictureStyle& style);

// The last page's styled picture, given back when the page, its colours and the style are what they were: a still screen costs a compare.
class Recolouring;

// While a fade shows the same page, `whole` is the colours whole it goes from or to: the page is upscaled once in those and drawn again
// in each step's, nothing upscaled (Recolouring), unless a step parts two colours those have as one.
class StyledCache {
public:
    const Picture& styled(const std::uint8_t* pixels, int width, int height, const std::vector<std::uint8_t>& palette, const PictureStyle& style,
                          const std::vector<std::uint8_t>* whole = nullptr);

    // The picture styled() last gave, and a number that changes whenever it does: what it's copied into needn't copy it again.
    const Picture& last() const { return picture_; }
    std::uint64_t version() const { return version_; }
    // The rows of last() changed since this was last asked, for a texture that holds it as it was then.
    PictureRows take_changed() { return std::exchange(changed_, PictureRows{}); }
    // The rows of last() changed since it was `version`: all of them if that's further back than it keeps.
    PictureRows changed_since(std::uint64_t version) const;

private:
    static constexpr std::size_t kKept = 8;
    void changed_whole();
    void changed(const PictureRows& rows);
    const Picture* recoloured(const std::uint8_t* pixels, int width, int height, const std::vector<std::uint8_t>& palette, const PictureStyle& style,
                              const std::vector<std::uint8_t>& whole);

    std::vector<std::uint8_t> pixels_;
    std::vector<std::uint8_t> palette_;
    Picture source_;  // the page in its colours, before styling
    PictureStyle style_;
    Picture picture_;
    std::uint64_t version_ = 0;
    PictureRows changed_;
    std::array<PictureRows, kKept> history_{};  // the rows each of the last kKept versions changed, at its version modulo kKept
    // The fade's: the page, its colours whole, the style, the colours the page was last upscaled in, that picture and what its
    // pixels are made of.
    std::vector<std::uint8_t> whole_pixels_;
    std::vector<std::uint8_t> whole_palette_;
    PictureStyle whole_style_;
    std::vector<std::uint8_t> made_in_;
    Picture whole_picture_;
    std::shared_ptr<Recolouring> recolouring_;
};

// The scale the style draws at: its own, brought down to the largest its scaler has.
int style_scale(const PictureStyle& style);

// Which scaler that is, in words, for Options.
std::string style_runs(const PictureStyle& style);

}  // namespace presentation
