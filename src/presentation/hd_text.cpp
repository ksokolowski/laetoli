// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "presentation/hd_text.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <utility>

#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
// Vendored single-header: silence its own -Wunused-function under -Werror.
#if defined(__GNUC__) || defined(__clang__)  // MSVC: C4068 unknown pragma
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "stb_truetype.h"
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif

namespace presentation {
namespace {

constexpr int kAlphaMax = 255;

std::uint32_t mix(std::uint32_t from, std::uint32_t to, float t) {
    const auto part = [&](int shift) {
        const int a = static_cast<int>((from >> shift) & 0xffu);
        const int b = static_cast<int>((to >> shift) & 0xffu);
        return static_cast<std::uint32_t>(a + static_cast<int>(std::lround((b - a) * t))) << shift;
    };
    return 0xff000000u | part(16) | part(8) | part(0);
}

std::uint32_t colour_at(const TextStyle& style, int y, int top, int cap_px) {
    if (cap_px <= 0) return style.middle;
    float t = static_cast<float>(y - top) / static_cast<float>(cap_px);
    t = std::clamp(t, 0.0f, 1.0f);
    if (t <= style.middle_at) return mix(style.top, style.middle, t / std::max(style.middle_at, 0.0001f));
    return mix(style.middle, style.bottom, (t - style.middle_at) / std::max(1.0f - style.middle_at, 0.0001f));
}

// Source-over, as the overlay's own pixels are blended.
void blend(Canvas& canvas, int x, int y, std::uint32_t colour, int alpha) {
    const int alpha_of_colour = static_cast<int>((colour >> 24) & 0xffu);
    alpha = alpha * alpha_of_colour / kAlphaMax;
    if (alpha <= 0) return;
    if (canvas.whole_width != 0 && x >= 0 && y >= 0 && x < canvas.whole_width && y < canvas.whole_height &&
        (x < canvas.window_left || y < canvas.window_top || x >= canvas.window_left + canvas.pixel_width() || y >= canvas.window_top + canvas.pixel_height())) {
        ++canvas.missed;
    }
    x -= canvas.window_left;
    y -= canvas.window_top;
    if (x < 0 || y < 0 || x >= canvas.pixel_width() || y >= canvas.pixel_height()) return;
    std::uint32_t& to = canvas.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(canvas.pixel_width()) + static_cast<std::size_t>(x)];
    const int sa = alpha;
    const int da = static_cast<int>((to >> 24) & 0xffu);
    if (da == kAlphaMax) {  // over an opaque pixel the result is opaque and each division is by a constant: the same values, without
                            // the handheld build's division in software
        const auto over = [&](int shift) {
            const int s = static_cast<int>((colour >> shift) & 0xffu);
            const int d = static_cast<int>((to >> shift) & 0xffu);
            return static_cast<std::uint32_t>((s * sa + d * (kAlphaMax - sa)) / kAlphaMax) << shift;
        };
        to = (static_cast<std::uint32_t>(kAlphaMax) << 24) | over(16) | over(8) | over(0);
        return;
    }
    const int out = sa + da * (kAlphaMax - sa) / kAlphaMax;
    if (out <= 0) {
        to = 0;
        return;
    }
    const auto part = [&](int shift) {
        const int s = static_cast<int>((colour >> shift) & 0xffu);
        const int d = static_cast<int>((to >> shift) & 0xffu);
        return static_cast<std::uint32_t>((s * sa + d * da * (kAlphaMax - sa) / kAlphaMax) / out) << shift;
    };
    to = (static_cast<std::uint32_t>(out) << 24) | part(16) | part(8) | part(0);
}

bool is_file(const std::string& path) {
    std::error_code error;
    return std::filesystem::is_regular_file(path, error);
}

std::string joined(const std::string& folder, const std::string& file) {
    if (folder.empty()) return file;
    return (std::filesystem::path(folder) / file).string();
}

}  // namespace

std::string find_font(const std::string& beside, const std::string& file) {
    if (const char* chosen = std::getenv("LAETOLI_FONT"); chosen != nullptr && *chosen != '\0') {
        std::error_code error;
        const std::string path = std::filesystem::is_directory(chosen, error) ? joined(chosen, file) : std::string(chosen);
        if (is_file(path)) return path;
    }
    std::vector<std::string> folders;
    if (!beside.empty()) {
        folders.push_back(joined(beside, "fonts"));
        folders.push_back(beside);
    }
    folders.push_back("fonts");
    folders.push_back("../fonts");
    folders.push_back("../../fonts");
    folders.push_back("../../../fonts");
#ifdef LAETOLI_SOURCE_DIR
    folders.push_back(std::string(LAETOLI_SOURCE_DIR) + "/assets/fonts");
#endif
    for (const std::string& folder : folders) {
        const std::string path = joined(folder, file);
        if (is_file(path)) return path;
    }
    return {};
}

struct HdText::Face {
    std::vector<unsigned char> data;
    stbtt_fontinfo info{};
};

namespace {

struct Mask {
    int width = 0;
    int height = 0;
    int xoff = 0;
    int yoff = 0;
    std::vector<std::uint8_t> alpha;
    std::vector<std::uint8_t> outline;
};

// The most of `count` values `step` apart from `from`, each within `pad` of its place, into `to`.
void most_within(const std::uint8_t* from, std::uint8_t* to, int count, std::size_t step, int pad) {
    for (int i = 0; i < count; ++i) {
        std::uint8_t best = 0;
        for (int j = std::max(0, i - pad); j <= std::min(count - 1, i + pad) && best < kAlphaMax; ++j) best = std::max(best, from[static_cast<std::size_t>(j) * step]);
        to[static_cast<std::size_t>(i) * step] = best;
    }
}

// The mask grown by `pad` pixels: a glyph's edge, which a filled glyph covers again. The most over a square is the most down the
// columns of the most along the rows.
void grow(Mask& mask, int pad) {
    mask.outline.assign(mask.alpha.size(), 0);
    if (mask.alpha.empty()) return;
    const auto width = static_cast<std::size_t>(mask.width);
    std::vector<std::uint8_t> rows(mask.alpha.size(), 0);
    for (std::size_t row = 0; row < static_cast<std::size_t>(mask.height); ++row) most_within(&mask.alpha[row * width], &rows[row * width], mask.width, 1, pad);
    for (std::size_t col = 0; col < width; ++col) most_within(&rows[col], &mask.outline[col], mask.height, width, pad);
}

// A glyph's coverage, with room around it for the edge.
Mask rasterise(const stbtt_fontinfo& info, int index, float scale, int cap_px) {
    Mask mask;
    int w = 0, h = 0, xoff = 0, yoff = 0;
    unsigned char* bitmap = stbtt_GetGlyphBitmap(&info, scale, scale, index, &w, &h, &xoff, &yoff);
    if (bitmap == nullptr || w <= 0 || h <= 0) {
        if (bitmap != nullptr) stbtt_FreeBitmap(bitmap, nullptr);
        return mask;
    }
    const int pad = std::max(1, cap_px / 12);
    mask.width = w + 2 * pad;
    mask.height = h + 2 * pad;
    mask.xoff = xoff - pad;
    mask.yoff = yoff - pad;
    mask.alpha.assign(static_cast<std::size_t>(mask.width) * static_cast<std::size_t>(mask.height), 0);
    for (int row = 0; row < h; ++row) {
        for (int col = 0; col < w; ++col) {
            const std::size_t at = static_cast<std::size_t>(row + pad) * static_cast<std::size_t>(mask.width) + static_cast<std::size_t>(col + pad);
            mask.alpha[at] = bitmap[static_cast<std::size_t>(row) * static_cast<std::size_t>(w) + static_cast<std::size_t>(col)];
        }
    }
    stbtt_FreeBitmap(bitmap, nullptr);
    grow(mask, pad);
    return mask;
}

// A glyph's coverage at its own scales across and down, a fraction of a pixel along, with room around it for an edge `pad` wide.
Mask rasterise_fitted(const stbtt_fontinfo& info, int index, float scale_x, float scale_y, float shift_x, int pad) {
    Mask mask;
    int w = 0, h = 0, xoff = 0, yoff = 0;
    unsigned char* bitmap = stbtt_GetGlyphBitmapSubpixel(&info, scale_x, scale_y, shift_x, 0.0f, index, &w, &h, &xoff, &yoff);
    if (bitmap == nullptr || w <= 0 || h <= 0) {
        if (bitmap != nullptr) stbtt_FreeBitmap(bitmap, nullptr);
        return mask;
    }
    mask.width = w + 2 * pad;
    mask.height = h + 2 * pad;
    mask.xoff = xoff - pad;
    mask.yoff = yoff - pad;
    mask.alpha.assign(static_cast<std::size_t>(mask.width) * static_cast<std::size_t>(mask.height), 0);
    for (int row = 0; row < h; ++row) {
        for (int col = 0; col < w; ++col) {
            mask.alpha[static_cast<std::size_t>(row + pad) * static_cast<std::size_t>(mask.width) + static_cast<std::size_t>(col + pad)] =
                bitmap[static_cast<std::size_t>(row) * static_cast<std::size_t>(w) + static_cast<std::size_t>(col)];
        }
    }
    stbtt_FreeBitmap(bitmap, nullptr);
    grow(mask, pad);
    return mask;
}

// Where a run of glyphs falls in the face's own units: each glyph and its pen, and the box of all their ink.
struct Run {
    std::vector<std::pair<int, float>> glyphs;  // index, pen
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    bool any = false;
};

Run run_of(const stbtt_fontinfo& info, const std::string& text);

}  // namespace

HdText::HdText() = default;
HdText::~HdText() = default;

bool HdText::load(const std::string& path) {
    face_.reset();
    glyphs_.clear();
    fitted_.clear();
    if (path.empty()) return false;
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::vector<unsigned char> data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (data.empty()) return false;
    auto face = std::make_unique<Face>();
    face->data = std::move(data);
    if (stbtt_InitFont(&face->info, face->data.data(), 0) == 0) return false;
    face_ = std::move(face);
    return true;
}

bool HdText::ok() const { return face_ != nullptr; }

namespace {

// The scale that puts a capital at cap_px, from the face's own H.
float scale_for_cap(const stbtt_fontinfo& info, int cap_px) {
    int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
    stbtt_GetCodepointBox(&info, 'H', &x0, &y0, &x1, &y1);
    const int height = y1 - y0;
    return height > 0 ? static_cast<float>(cap_px) / static_cast<float>(height) : stbtt_ScaleForPixelHeight(&info, static_cast<float>(cap_px));
}

int advance_of(const stbtt_fontinfo& info, std::uint32_t code, float scale, std::uint32_t previous) {
    const int glyph = stbtt_FindGlyphIndex(&info, static_cast<int>(code));
    const int before = previous != 0 ? stbtt_FindGlyphIndex(&info, static_cast<int>(previous)) : 0;
    int advance = 0, bearing = 0;
    if (glyph != 0) {
        stbtt_GetGlyphHMetrics(&info, glyph, &advance, &bearing);
    } else {
        stbtt_GetCodepointHMetrics(&info, ' ', &advance, &bearing);
    }
    int width = static_cast<int>(std::lround(static_cast<float>(advance) * scale));
    if (before != 0 && glyph != 0) {
        width += static_cast<int>(std::lround(static_cast<float>(stbtt_GetGlyphKernAdvance(&info, before, glyph)) * scale));
    }
    return width;
}

}  // namespace

int HdText::measure(const std::string& text, int cap_px, int tracking_px) const {
    if (!face_ || cap_px <= 0) return 0;
    const float scale = scale_for_cap(face_->info, cap_px);
    int width = 0;
    std::uint32_t previous = 0;
    for (const char raw : text) {
        const std::uint32_t code = static_cast<unsigned char>(raw);
        width += advance_of(face_->info, code, scale, previous) + tracking_px;
        previous = code;
    }
    return width;
}

const HdText::Glyph& HdText::glyph(std::uint32_t code, int cap_px) const {
    const std::uint64_t key = static_cast<std::uint64_t>(code) | static_cast<std::uint64_t>(cap_px) << 32;
    const auto found = glyphs_.find(key);
    if (found != glyphs_.end()) return found->second;

    Glyph glyph;
    const int index = stbtt_FindGlyphIndex(&face_->info, static_cast<int>(code));
    if (index != 0) {
        Mask mask = rasterise(face_->info, index, scale_for_cap(face_->info, cap_px), cap_px);
        glyph.width = mask.width;
        glyph.height = mask.height;
        glyph.xoff = mask.xoff;
        glyph.yoff = mask.yoff;
        glyph.alpha = std::move(mask.alpha);
        glyph.outline = std::move(mask.outline);
    }
    return glyphs_.emplace(key, std::move(glyph)).first->second;
}

void HdText::stamp(Canvas& canvas, const Glyph& glyph, int left, int top, int row, std::uint32_t colour, const std::vector<std::uint8_t>& mask) {
    for (int col = 0; col < glyph.width; ++col) {
        const std::size_t at = static_cast<std::size_t>(row) * static_cast<std::size_t>(glyph.width) + static_cast<std::size_t>(col);
        blend(canvas, left + col, top + row, colour, mask[at]);
    }
}

void HdText::draw(Canvas& canvas, int x, int baseline, const std::string& text, const TextStyle& style, int cap_px, int tracking_px) const {
    if (!face_ || cap_px <= 0) return;
    const float scale = scale_for_cap(face_->info, cap_px);
    const int top = baseline - cap_px;
    int pen = x;
    std::uint32_t previous = 0;
    for (const char raw : text) {
        const std::uint32_t code = static_cast<unsigned char>(raw);
        const Glyph& drawn = glyph(code, cap_px);
        if (!drawn.alpha.empty()) {
            const int left = pen + drawn.xoff;
            const int upper_y = baseline + drawn.yoff;
            if (style.has_shadow()) {
                const int dx = style.shadow_dx * canvas.scale, dy = style.shadow_dy * canvas.scale;
                for (int row = 0; row < drawn.height; ++row) stamp(canvas, drawn, left + dx, upper_y + dy, row, style.shadow, drawn.outline);
            }
            for (int row = 0; row < drawn.height; ++row) stamp(canvas, drawn, left, upper_y, row, style.outline, drawn.outline);
            for (int row = 0; row < drawn.height; ++row) stamp(canvas, drawn, left, upper_y, row, colour_at(style, upper_y + row, top, cap_px), drawn.alpha);
        }
        pen += advance_of(face_->info, code, scale, previous) + tracking_px;
        previous = code;
    }
}

namespace {

Run run_of(const stbtt_fontinfo& info, const std::string& text) {
    Run run;
    float pen = 0.0f;
    int previous = 0;
    for (const char raw : text) {
        const int index = stbtt_FindGlyphIndex(&info, static_cast<int>(static_cast<unsigned char>(raw)));
        if (previous != 0 && index != 0) pen += static_cast<float>(stbtt_GetGlyphKernAdvance(&info, previous, index));
        int x0 = 0, y0 = 0, x1 = 0, y1 = 0;
        if (index != 0 && stbtt_GetGlyphBox(&info, index, &x0, &y0, &x1, &y1) != 0 && x1 > x0 && y1 > y0) {
            const int left = static_cast<int>(std::floor(pen)) + x0;
            const int right = static_cast<int>(std::ceil(pen)) + x1;
            run.x0 = run.any ? std::min(run.x0, left) : left;
            run.x1 = run.any ? std::max(run.x1, right) : right;
            run.y0 = run.any ? std::min(run.y0, y0) : y0;
            run.y1 = run.any ? std::max(run.y1, y1) : y1;
            run.any = true;
        }
        run.glyphs.emplace_back(index, pen);
        int advance = 0, bearing = 0;
        stbtt_GetGlyphHMetrics(&info, index, &advance, &bearing);
        pen += static_cast<float>(advance);
        previous = index;
    }
    return run;
}

}  // namespace

// A fitted glyph's shadow, outline and fill, its top left `at`; the gradient runs down `box`.
void HdText::stamp_fitted(Canvas& canvas, const Glyph& drawn, std::pair<int, int> at, const TextStyle& style, const Box& box) {
    const auto [x, y] = at;
    if (style.has_shadow()) {
        for (int row = 0; row < drawn.height; ++row) stamp(canvas, drawn, x + style.shadow_dx * canvas.scale, y + style.shadow_dy * canvas.scale, row, style.shadow, drawn.outline);
    }
    for (int row = 0; row < drawn.height; ++row) stamp(canvas, drawn, x, y, row, style.outline, drawn.outline);
    for (int row = 0; row < drawn.height; ++row) stamp(canvas, drawn, x, y, row, colour_at(style, y + row, box.top, box.height), drawn.alpha);
}

const HdText::Glyph& HdText::fitted(const FittedKey& key) const {
    const auto found = fitted_.find(key);
    if (found != fitted_.end()) return found->second;
    Mask mask = rasterise_fitted(face_->info, key.index, key.scale_x, key.scale_y, key.shift_x, key.edge);
    Glyph glyph;
    glyph.width = mask.width;
    glyph.height = mask.height;
    glyph.xoff = mask.xoff;
    glyph.yoff = mask.yoff;
    glyph.alpha = std::move(mask.alpha);
    glyph.outline = std::move(mask.outline);
    return fitted_.emplace(key, std::move(glyph)).first->second;
}

void HdText::draw_fitted(Canvas& canvas, const Box& box, const std::string& text, const TextStyle& style, int edge) const {
    const auto [left, top, width, height] = box;
    if (!face_ || width <= 0 || height <= 0) return;
    const Run run = run_of(face_->info, text);
    if (!run.any) return;
    const float scale_x = static_cast<float>(width) / static_cast<float>(run.x1 - run.x0);
    const float scale_y = static_cast<float>(height) / static_cast<float>(run.y1 - run.y0);
    const float baseline = static_cast<float>(top) + static_cast<float>(run.y1) * scale_y;  // the face's y runs up
    for (const auto& [index, pen] : run.glyphs) {
        if (index == 0) continue;
        const float origin = static_cast<float>(left) + (pen - static_cast<float>(run.x0)) * scale_x;
        const Glyph& drawn = fitted({index, scale_x, scale_y, origin - std::floor(origin), edge});
        if (drawn.alpha.empty()) continue;
        stamp_fitted(canvas, drawn, {static_cast<int>(std::floor(origin)) + drawn.xoff, static_cast<int>(std::lround(baseline)) + drawn.yoff}, style, box);
    }
}

}  // namespace presentation
