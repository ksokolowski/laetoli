// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "presentation/banner_text.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <string>

#include "presentation/canvas.hpp"
#include "presentation/layered_draw.hpp"

namespace presentation {
namespace {

constexpr std::uint16_t kEffectSlots = 0x5450;
constexpr std::uint16_t kEffectCount = 0x10;
constexpr std::uint16_t kSlotStride = 0x12;

struct Word {
    std::uint16_t frame;
    const char* says;  // a character each as the sprite has them; X for the times sign
};

// The effect kinds that are words and scores: the frame each is drawn with.
constexpr std::array<Word, 27> kWords{{
    {0x4a, "100"},    {0x4b, "200"},     {0x4c, "300"},     {0x4d, "500"},     {0x4e, "600"},     {0x4f, "700"},   {0x50, "750"},
    {0x51, "800"},    {0x52, "1000"},    {0x53, "2000"},    {0x54, "5000"},    {0x55, "8000"},    {0x56, "10.000"}, {0x57, "20.000"},
    {0x58, "30.000"}, {0x59, "60.000"},  {0x5a, "100.000"}, {0xe0, "X2"},      {0xe1, "X3"},      {0x12d, "X4"},   {0x12e, "X6"},
    {0x12f, "X8"},    {0xe3, "UP"},      {0xe4, "YUCK!!"},  {0xe5, "EXTRA!"},  {0xe6, "SUPER!"},  {0xe7, "YEAH!"},
}};

constexpr std::uint8_t kEdge = 6;           // every banner's edge, and its shade a pixel right and down
constexpr std::uint16_t kRingFrame = 0x5a;  // 100.000: each digit ringed in kRing between two edges
constexpr std::uint8_t kRing = 5;
constexpr std::uint16_t kLifeFrame = 0xe3;  // 1UP: the hero's face, then UP in kLetters
constexpr std::uint8_t kLetters = 7;
constexpr float kMiddleAt = 0.6f;

// A character's fill as found: its box, inclusive, and its pixels.
struct Part {
    int x0 = 1 << 20;
    int y0 = 1 << 20;
    int x1 = -1;
    int y1 = -1;
    std::vector<int> pixels;
};

void grow(Part& p, int x, int y) {
    p.x0 = std::min(p.x0, x);
    p.x1 = std::max(p.x1, x);
    p.y0 = std::min(p.y0, y);
    p.y1 = std::max(p.y1, y);
}

bool is_fill(const systems::LayerImage& image, int ring, std::size_t at) { return image.opaque[at] != 0 && image.colour[at] != kEdge && image.colour[at] != ring; }

// The fill pixels joined to `from` across sides.
Part part_from(const systems::LayerImage& image, int ring, int from, std::vector<std::uint8_t>& seen) {
    Part part;
    std::vector<int> stack{from};
    seen[static_cast<std::size_t>(from)] = 1;
    while (!stack.empty()) {
        const int at = stack.back();
        stack.pop_back();
        part.pixels.push_back(at);
        const int x = at % image.width;
        const int y = at / image.width;
        grow(part, x, y);
        const std::array<std::pair<int, int>, 4> next{{{x - 1, y}, {x + 1, y}, {x, y - 1}, {x, y + 1}}};
        for (const auto& [nx, ny] : next) {
            if (nx < 0 || ny < 0 || nx >= image.width || ny >= image.height) continue;
            const int n = ny * image.width + nx;
            if (seen[static_cast<std::size_t>(n)] == 0 && is_fill(image, ring, static_cast<std::size_t>(n))) {
                seen[static_cast<std::size_t>(n)] = 1;
                stack.push_back(n);
            }
        }
    }
    return part;
}

// The fill's parts from left to right, those sharing most of their columns made one: a !'s bar and its dot.
std::vector<Part> characters(const systems::LayerImage& image, int ring) {
    std::vector<std::uint8_t> seen(image.colour.size(), 0);
    std::vector<Part> parts;
    for (std::size_t at = 0; at < image.colour.size(); ++at) {
        if (seen[at] == 0 && is_fill(image, ring, at)) parts.push_back(part_from(image, ring, static_cast<int>(at), seen));
    }
    std::sort(parts.begin(), parts.end(), [](const Part& a, const Part& b) { return a.x0 < b.x0; });
    std::vector<Part> merged;
    for (Part& p : parts) {
        if (!merged.empty()) {
            Part& m = merged.back();
            const int overlap = std::min(m.x1, p.x1) - std::max(m.x0, p.x0) + 1;
            const int narrower = std::min(m.x1 - m.x0, p.x1 - p.x0) + 1;
            if (overlap * 2 > narrower) {
                grow(m, p.x0, p.y0);
                grow(m, p.x1, p.y1);
                m.pixels.insert(m.pixels.end(), p.pixels.begin(), p.pixels.end());
                continue;
            }
        }
        merged.push_back(std::move(p));
    }
    return merged;
}

// The commonest colour of a part's rows [from, to], or -1 for none.
int commonest(const systems::LayerImage& image, const Part& part, int from, int to) {
    std::array<int, 256> count{};
    for (const int at : part.pixels) {
        const int y = at / image.width;
        if (y >= from && y <= to) ++count[image.colour[static_cast<std::size_t>(at)]];
    }
    const auto most = std::max_element(count.begin(), count.end());
    return *most == 0 ? -1 : static_cast<int>(most - count.begin());
}

BannerGlyph glyph_of(const systems::LayerImage& image, const Part& p, char says) {
    const int h = p.y1 - p.y0 + 1;
    const int top = commonest(image, p, p.y0, p.y0 + std::max(h / 3 - 1, 0));
    const int middle = commonest(image, p, p.y0 + h / 3, p.y1 - h / 3);
    const int bottom = commonest(image, p, p.y1, p.y1);
    const auto byte = [](int i) { return static_cast<std::uint8_t>(i); };
    return {p.x0, p.y0, p.x1 - p.x0 + 1, h, says, byte(top), byte(middle < 0 ? top : middle), byte(bottom)};
}

std::uint32_t argb(std::uint8_t index, const std::vector<std::uint8_t>& palette) {
    const Rgba c = colour_of(index, palette);
    return 0xff000000u | static_cast<std::uint32_t>(c[0]) << 16 | static_cast<std::uint32_t>(c[1]) << 8 | c[2];
}

TextStyle style_of(const BannerGlyph& g, const std::vector<std::uint8_t>& palette) {
    const std::uint32_t edge = argb(kEdge, palette);
    return {argb(g.top_colour, palette), argb(g.middle_colour, palette), argb(g.bottom_colour, palette), kMiddleAt, edge, edge, 1, 1, argb(g.middle_colour, palette)};
}

TextStyle in_one(TextStyle style, std::uint32_t colour) {
    style.top = style.middle = style.bottom = style.flat = colour;
    return style;
}

// The 1UP's face, the sprite's own as upscaled.
void keep_face(Canvas& canvas, const Picture& sprite, int columns) {
    for (int y = 0; y < std::min(sprite.height, canvas.pixel_height()); ++y) {
        for (int x = 0; x < std::min({columns, sprite.width, canvas.pixel_width()}); ++x) {
            const std::uint8_t* p = &sprite.rgba[(static_cast<std::size_t>(y) * static_cast<std::size_t>(sprite.width) + static_cast<std::size_t>(x)) * 4];
            canvas.pixel(x, y, static_cast<std::uint32_t>(p[3]) << 24 | static_cast<std::uint32_t>(p[0]) << 16 | static_cast<std::uint32_t>(p[1]) << 8 | p[2]);
        }
    }
}

Picture with_alpha(const Canvas& canvas) {
    Picture out{canvas.pixel_width(), canvas.pixel_height(), {}};
    out.rgba.resize(canvas.pixels.size() * 4);
    std::size_t to = 0;
    for (const std::uint32_t pixel : canvas.pixels) {
        out.rgba[to++] = static_cast<std::uint8_t>((pixel >> 16) & 0xffu);
        out.rgba[to++] = static_cast<std::uint8_t>((pixel >> 8) & 0xffu);
        out.rgba[to++] = static_cast<std::uint8_t>(pixel & 0xffu);
        out.rgba[to++] = static_cast<std::uint8_t>(pixel >> 24);
    }
    return out;
}

}  // namespace

const std::vector<std::uint16_t>& banner_frames() {
    static const std::vector<std::uint16_t> frames = [] {
        std::vector<std::uint16_t> out(kWords.size());
        std::transform(kWords.begin(), kWords.end(), out.begin(), [](const Word& w) { return w.frame; });
        return out;
    }();
    return frames;
}

bool in_effect_slot(std::uint16_t slot) { return slot >= kEffectSlots && slot < kEffectSlots + kEffectCount * kSlotStride && (slot - kEffectSlots) % kSlotStride == 0; }

std::optional<BannerLayout> banner_layout(std::uint16_t frame, const systems::LayerImage& image) {
    const auto word = std::find_if(kWords.begin(), kWords.end(), [&](const Word& w) { return w.frame == frame; });
    if (word == kWords.end() || image.width <= 0) return std::nullopt;
    BannerLayout layout;
    if (frame == kRingFrame) layout.ring = kRing;
    std::vector<Part> parts = characters(image, layout.ring);
    if (frame == kLifeFrame) {
        parts.erase(std::remove_if(parts.begin(), parts.end(), [&](const Part& p) { return glyph_of(image, p, ' ').middle_colour != kLetters; }), parts.end());
        if (!parts.empty()) layout.keep_to = parts.front().x0 - 2;
    }
    const std::string says = word->says;
    if (parts.size() != says.size()) return std::nullopt;
    for (std::size_t i = 0; i < parts.size(); ++i) layout.glyphs.push_back(glyph_of(image, parts[i], says[i]));
    return layout;
}

Picture banner_picture(const BannerLayout& layout, const systems::LayerImage& image, const Picture& sprite, int scale, const std::vector<std::uint8_t>& palette, const HdText& face) {
    Canvas canvas{image.width, image.height, scale};
    if (layout.keep_to >= 0) keep_face(canvas, sprite, (layout.keep_to + 1) * scale);
    const auto box = [&](const BannerGlyph& g) { return HdText::Box{g.left * scale, g.top * scale, g.width * scale, g.height * scale}; };
    for (const BannerGlyph& g : layout.glyphs) {
        TextStyle edge = in_one(style_of(g, palette), argb(kEdge, palette));
        if (layout.ring >= 0) {
            face.draw_fitted(canvas, box(g), std::string(1, g.says), edge, 3 * scale);
            TextStyle ring = edge;
            ring.outline = argb(static_cast<std::uint8_t>(layout.ring), palette);
            ring.shadow = 0;
            face.draw_fitted(canvas, box(g), std::string(1, g.says), ring, 2 * scale);
            edge.shadow = 0;
        }
        face.draw_fitted(canvas, box(g), std::string(1, g.says), edge, scale);
    }
    for (const BannerGlyph& g : layout.glyphs) {
        TextStyle fill = style_of(g, palette);
        fill.outline = 0;
        fill.shadow = 0;
        face.draw_fitted(canvas, box(g), std::string(1, g.says), fill, scale);
    }
    return with_alpha(canvas);
}

}  // namespace presentation
