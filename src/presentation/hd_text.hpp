// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstdint>
#include <map>
#include <memory>
#include <string>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

#include "presentation/canvas.hpp"

namespace presentation {

// A face's colours, as the original's fonts have them: a gradient down a capital, a dark edge, and a shade to the right and foot.
// The offsets are the game's pixels, so a scaled picture keeps the same bevel.
struct TextStyle {
    std::uint32_t top = 0xffffffff;
    std::uint32_t middle = 0xffffffff;
    std::uint32_t bottom = 0xff808080;
    float middle_at = 0.5f;
    std::uint32_t outline = 0xff000000;
    std::uint32_t shadow = 0;
    int shadow_dx = 0;
    int shadow_dy = 0;
    std::uint32_t flat = 0xffffffff;  // the bitmap font's, which carries its own shading

    bool has_shadow() const { return (shadow >> 24) != 0; }
};

// The game's own faces, read from its palettes.
namespace text_style {

// The first font's palette: pale yellow at a letter's top, olive at its foot, on black. The header keeps the bright end.
inline constexpr TextStyle kMenu{0xfff3f371, 0xffe3c300, 0xff514100, 0.45f, 0xff000000, 0, 0, 0, 0xffc8c8d0};
inline constexpr TextStyle kHeader{0xfffff6c0, 0xfff3e300, 0xffe3a282, 0.55f, 0xff000000, 0, 0, 0, 0xffffd860};
inline constexpr TextStyle kChosen{0xffffffff, 0xfff3f371, 0xffe3c320, 0.55f, 0xff000000, 0, 0, 0, 0xffffffff};
inline constexpr TextStyle kFaint{0xffb29200, 0xff927100, 0xff514100, 0.5f, 0xff000000, 0, 0, 0, 0xff8888a0};
inline constexpr TextStyle kHint{0xffffffff, 0xfff3f371, 0xffe3c320, 0.55f, 0xff000000, 0, 0, 0, 0xffffffff};

// Text on the menu's gold selection bar: the bar's own blue, dark at both ends, with a light edge.
inline constexpr TextStyle kOnGold{0xff101018, 0xff30489c, 0xff101018, 0.5f, 0xfff3f371, 0, 0, 0, 0xff30489c};

// The status bar's: a peach highlight, gold, brown, a grey shade, and a black edge.
inline constexpr TextStyle kHud{0xfff3e3c3, 0xffe3c320, 0xffa26141, 0.4f, 0xff000000, 0xffa2a2a2, 1, 1, 0xffe3c320};

// The big font's: gold over orange, with a black edge on the blue pattern.
inline constexpr TextStyle kBanner{0xfff3e3c3, 0xffe3c320, 0xffd38251, 0.5f, 0xff000000, 0xffd38251, 1, 1, 0xffe3c320};

// The tally's: gold over brown.
inline constexpr TextStyle kTally{0xfff3e3c3, 0xffe3c320, 0xffa26141, 0.5f, 0xff000000, 0xffa26141, 1, 1, 0xffe3c320};

}  // namespace text_style

// Where a bundled font is: $LAETOLI_FONT (a file, or a folder holding it), beside the executable's fonts, the build's fonts, or the
// source tree's. Empty when it isn't found.
std::string find_font(const std::string& beside, const std::string& file);

// A TrueType face, rasterised at the size a capital is wanted. Glyphs are kept once drawn; a missing font leaves ok() false and the
// caller on the bitmap face.
class HdText {
public:
    HdText();
    ~HdText();
    HdText(const HdText&) = delete;
    HdText& operator=(const HdText&) = delete;

    bool load(const std::string& path);
    bool ok() const;

    // Our pixels, at the capital height given.
    int measure(const std::string& text, int cap_px, int tracking_px = 0) const;
    // The baseline's our pixels; x is the pen's. The text is drawn as written.
    void draw(Canvas& canvas, int x, int baseline, const std::string& text, const TextStyle& style, int cap_px, int tracking_px = 0) const;
    // A box in our pixels.
    struct Box {
        int left = 0;
        int top = 0;
        int width = 0;
        int height = 0;
    };
    // The text's ink made to fill a box exactly, across and down apart, as a game glyph's own box is filled; `edge` is our pixels. The
    // gradient runs down the box.
    void draw_fitted(Canvas& canvas, const Box& box, const std::string& text, const TextStyle& style, int edge) const;
    // How many fitted glyphs are kept: each is rasterised and its edge grown once.
    std::size_t fitted_kept() const { return fitted_.size(); }

private:
    struct Face;
    // Defined here, not where it's used: GCC 11's unordered_map, Ubuntu 22.04's and so the AppImage's, wants its value complete.
    struct Glyph {
        int width = 0;
        int height = 0;
        int xoff = 0;
        int yoff = 0;
        std::vector<std::uint8_t> alpha;
        std::vector<std::uint8_t> outline;
    };
    const Glyph& glyph(std::uint32_t code, int cap_px) const;
    // A fitted glyph's mask, by the glyph, its scales across and down, the part of a pixel it's shifted, and its edge.
    struct FittedKey {
        int index = 0;
        float scale_x = 0.0f;
        float scale_y = 0.0f;
        float shift_x = 0.0f;
        int edge = 0;
        bool operator<(const FittedKey& o) const { return std::tie(index, scale_x, scale_y, shift_x, edge) < std::tie(o.index, o.scale_x, o.scale_y, o.shift_x, o.edge); }
    };
    const Glyph& fitted(const FittedKey& key) const;
    // One row of a glyph's mask, blended in.
    static void stamp(Canvas& canvas, const Glyph& glyph, int left, int top, int row, std::uint32_t colour, const std::vector<std::uint8_t>& mask);
    static void stamp_fitted(Canvas& canvas, const Glyph& drawn, std::pair<int, int> at, const TextStyle& style, const Box& box);

    std::unique_ptr<Face> face_;
    mutable std::unordered_map<std::uint64_t, Glyph> glyphs_;
    mutable std::map<FittedKey, Glyph> fitted_;
};

}  // namespace presentation
