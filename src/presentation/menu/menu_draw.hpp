// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "presentation/canvas.hpp"
#include "presentation/hd_text.hpp"
#include "presentation/menu/menu.hpp"

namespace presentation {

// What's drawn over a page: the game's 320 by 200, ARGB, in colours of its own, as a level's 16 are the level's and fade with it.
struct MenuCanvas : Canvas {
    static constexpr int kWidth = 320;
    static constexpr int kHeight = 200;
    MenuCanvas() : Canvas(kWidth, kHeight, 1) {}
    MenuCanvas(int width, int height, int scale) : Canvas(width, height, scale) {}
};

// A character cell of the game's first font. A letter's case doesn't matter.
inline constexpr int kCharWidth = 8;
inline constexpr int kCharHeight = 12;

// One face, either the page's bitmap font or an HD one. The HD capital's height and its top from the cell's top are our pixels, so
// a scaled canvas keeps the layout the bitmap face has.
struct TextFace {
    const std::vector<std::uint8_t>* fonts = nullptr;
    const HdText* hd = nullptr;
    int cap_px = 0;
    int top_px = 0;
    int scale = 1;

    bool hd_ready() const { return hd != nullptr && hd->ok() && cap_px > 0 && scale > 0; }
    int width_of(const std::string& text) const;
    void draw(Canvas& canvas, int x, int y, const std::string& text, const TextStyle& style) const;
};

// A menu's two faces: rows in the body's, its heading in the display's.
struct MenuText {
    TextFace body;
    TextFace header;
};

// Olduvai's menu colours: a dark slab, a cyan header, grey rows, the chosen one white, faint hints, and green for what's being changed.
namespace menu_colour {
inline constexpr std::uint32_t kPauseDim = 0x96080b10, kSlab = 0xe010141b, kHeader = 0xff7fd1ff, kText = 0xffcdd6e0, kSelected = 0xffffffff, kValue = 0xffd2dce8, kFaint = 0xff7d8794,
                               kAccent = 0xff9effa0, kEdge = 0xff10121a, kField = 0xff1c222c;
}  // namespace menu_colour

// Flat text in one of those.
TextStyle menu_style(std::uint32_t colour);

// A row's height in the game's pixels: Olduvai's 11 for an HD face, 13 for the game's font, which is 12 high.
int row_height(const TextFace& face);

// Where a row's text starts, and its middle, our pixels.
float row_middle(const TextFace& face, int y, int scale);

void draw_text(Canvas& canvas, const std::vector<std::uint8_t>& fonts, int x, int y, const std::string& text, std::uint32_t colour);

// Where a shown row's parts are drawn, in the game's pixels, [left, right): its label, and up to two values. A part that isn't
// there is empty. With the slab's own sides, so that what's laid out can be checked against it.
struct Span {
    int left = 0;
    int right = 0;
    bool empty() const { return right <= left; }
};
struct RowSpans {
    std::string label_text;
    Span label, value, value2;
};
struct MenuSpans {
    Span slab;
    Span header;
    std::vector<RowSpans> rows;
};
MenuSpans menu_spans(const Canvas& canvas, const MenuText& text, const Menu& menu, int origin_x = 0);

// The whole menu, as Olduvai's: a slab in the middle of the picture with the screen's header and its rows, the bone at the chosen
// one, the values to the right. `dim` darkens the page around it, for a game standing still. The cursor's row is kept in view. In a
// picture wider than the game's, `origin_x` puts the slab over the game's own 320, which the picture has in its middle.
void draw_menu(Canvas& canvas, const MenuText& text, const Menu& menu, int origin_x = 0, bool dim = true);

}  // namespace presentation
