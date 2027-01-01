// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "presentation/hd_text.hpp"
#include "presentation/picture.hpp"

namespace presentation {

// One of the summary's letters or digits: what it says, and the box its ink fills on the page, in the game's pixels.
struct TallyGlyph {
    int left = 0;
    int top = 0;
    int width = 0;
    int height = 0;
    char says = ' ';
    TextStyle style;  // in the colours the page's own glyph has
};

// The style a glyph's own pixels ask for, from how many it has of each colour: `counts` by the page's 16. Its darkest is the edge,
// the commonest of the rest the fill, a lighter one the top's light, and a darker one the shade, right and down.
TextStyle tally_style(const std::array<int, 16>& counts, const std::vector<std::uint8_t>& palette);

// How the summary's text is drawn in the face: B of the seven looks in docs/HD_TEXT.md, the status bar's own recipe. Another is a change of kTallyLook's line:
//   A bold, shade, full edge      B bold, no shade, full edge      C bold, no shade, thin edge
//   D regular, shade, full edge   E regular, no shade, full edge   F regular, no shade, thin edge   G regular, shade, thin edge
// The shade is the glyph's darker colour, a pixel right and down, behind the letter and inside the edge that goes round both.
struct TallyLook {
    bool bold = true;        // the bar's face, not the menu's
    bool shade = false;
    bool thin_edge = false;  // a third of a game pixel, not a whole one
};
inline constexpr TallyLook kTallyLook{true, false, false};

// Each in the face, its ink filling its box. The picture is the page's, `scale` times its size.
void draw_tally_glyphs(Picture& picture, int scale, const std::vector<TallyGlyph>& glyphs, const HdText& face, const TallyLook& look = kTallyLook);

}  // namespace presentation
