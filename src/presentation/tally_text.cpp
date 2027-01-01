// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "presentation/tally_text.hpp"

#include <algorithm>
#include <string>

#include "core/planar.hpp"
#include "presentation/canvas.hpp"
#include "presentation/layered_draw.hpp"

namespace presentation {

namespace {

std::uint32_t argb(const Rgba& c) { return 0xff000000u | static_cast<std::uint32_t>(c[0]) << 16 | static_cast<std::uint32_t>(c[1]) << 8 | c[2]; }
int light(const Rgba& c) { return 2 * c[0] + 5 * c[1] + c[2]; }

}  // namespace

TextStyle tally_style(const std::array<int, 16>& counts, const std::vector<std::uint8_t>& palette) {
    constexpr int kFew = 3;  // fewer pixels than this of a colour are a corner's, not a part of the letter
    int edge = -1;
    for (int i = 1; i < 16; ++i) {
        if (counts[static_cast<std::size_t>(i)] >= kFew && (edge < 0 || light(colour_of(static_cast<std::uint8_t>(i), palette)) < light(colour_of(static_cast<std::uint8_t>(edge), palette)))) edge = i;
    }
    int fill = -1;
    for (int i = 1; i < 16; ++i) {
        if (i != edge && counts[static_cast<std::size_t>(i)] >= kFew && (fill < 0 || counts[static_cast<std::size_t>(i)] > counts[static_cast<std::size_t>(fill)])) fill = i;
    }
    if (fill < 0) fill = edge;
    if (fill < 0) return text_style::kTally;
    const auto of = [&](int i) { return colour_of(static_cast<std::uint8_t>(i), palette); };
    int top = fill;
    int shade = -1;
    for (int i = 1; i < 16; ++i) {
        if (i == edge || i == fill || counts[static_cast<std::size_t>(i)] < kFew) continue;
        if (light(of(i)) > light(of(top))) top = i;
        if (light(of(i)) < light(of(fill)) && (shade < 0 || counts[static_cast<std::size_t>(i)] > counts[static_cast<std::size_t>(shade)])) shade = i;
    }
    TextStyle style;
    style.top = argb(of(top));
    style.middle = style.bottom = style.flat = argb(of(fill));
    style.middle_at = 0.3f;
    style.outline = edge >= 0 ? argb(of(edge)) : 0xff000000u;
    style.shadow = shade >= 0 ? argb(of(shade)) : 0;
    style.shadow_dx = style.shadow_dy = shade >= 0 ? 1 : 0;
    return style;
}

// Drawn on a window round the cells: the whole picture to a canvas and back was 21 ms of the A12's 41 a summary's page. Should the
// face reach past the window, the whole picture after all, so what's drawn is the same.
void draw_tally_glyphs(Picture& picture, int scale, const std::vector<TallyGlyph>& glyphs, const HdText& face, const TallyLook& look) {
    constexpr int kWidth = core::IndexedFrame::kWidth, kHeight = core::IndexedFrame::kHeight;
    constexpr int kMargin = 8;  // game pixels round the cells, for the edge and the shade
    if (glyphs.empty()) return;
    const int edge = look.thin_edge ? std::max(scale / 3, 1) : scale;
    const auto draw = [&](Canvas& canvas) {
        for (const TallyGlyph& g : glyphs) {
            TextStyle style = g.style;
            if (!look.shade) style.shadow = 0;
            face.draw_fitted(canvas, {g.left * scale, g.top * scale, g.width * scale, g.height * scale}, std::string(1, g.says), style, edge);
        }
    };
    int left = kWidth, top = kHeight, right = 0, bottom = 0;
    for (const TallyGlyph& g : glyphs) {
        left = std::min(left, g.left - kMargin);
        top = std::min(top, g.top - kMargin);
        right = std::max(right, g.left + g.width + kMargin);
        bottom = std::max(bottom, g.top + g.height + kMargin);
    }
    left = std::max(left, 0);
    top = std::max(top, 0);
    right = std::min(right, kWidth);
    bottom = std::min(bottom, kHeight);
    if (left < right && top < bottom) {
        Canvas window = canvas_window(picture, left, top, right - left, bottom - top, scale);
        draw(window);
        if (window.missed == 0) {
            put_window(window, picture);
            return;
        }
    }
    Canvas canvas = canvas_of(picture, kWidth, kHeight, scale);
    draw(canvas);
    picture_of(canvas, picture);
}

}  // namespace presentation
