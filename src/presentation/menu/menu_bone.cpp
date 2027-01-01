// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "presentation/menu/menu_bone.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace presentation {
namespace {

// The bone's shape, as Olduvai's: the score bone's 25 by 13.
struct Bone {
    float middle = 0;
    float height = 0;
    float left_knob = 0;
    float right_knob = 0;
    float knob = 0;   // a knob's radius
    float shaft = 0;  // half the shaft's thickness
    float knob_off = 0;

    // How far a point is from the edge: below 0 inside.
    float distance(float x, float y) const {
        const float along = std::clamp(x, left_knob, right_knob);
        float d = std::hypot(x - along, y - middle) - shaft;
        for (const float kx : {left_knob, right_knob}) {
            for (const float side : {-1.0f, 1.0f}) d = std::min(d, std::hypot(x - kx, y - (middle + side * knob_off)) - knob);
        }
        return d;
    }
};

std::uint8_t mix(std::uint32_t over, std::uint32_t under, int shift, float a) {
    const float o = static_cast<float>(over >> shift & 0xffu);
    const float u = static_cast<float>(under >> shift & 0xffu);
    return static_cast<std::uint8_t>(o * a + u * (1.0f - a));
}

void blend(Canvas& canvas, int x, int y, std::uint32_t colour, float a) {
    if (x < 0 || y < 0 || x >= canvas.pixel_width() || y >= canvas.pixel_height() || a <= 0.0f) return;
    std::uint32_t& at = canvas.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(canvas.pixel_width()) + static_cast<std::size_t>(x)];
    const float under_a = static_cast<float>(at >> 24) / 255.0f;
    const auto alpha = static_cast<std::uint32_t>(std::lround(255.0f * (a + under_a * (1.0f - a))));
    at = alpha << 24 | static_cast<std::uint32_t>(mix(colour, at, 16, a)) << 16 | static_cast<std::uint32_t>(mix(colour, at, 8, a)) << 8 | mix(colour, at, 0, a);
}

// Bone white, lighter at the top as the sprite art is, inside; a dark line round it.
void shade(Canvas& canvas, const Bone& bone, int x, int y, float edge) {
    constexpr float kSoft = 0.8f;  // the anti-aliased band, our pixels
    const float d = bone.distance(static_cast<float>(x) + 0.5f, static_cast<float>(y) + 0.5f);
    if (d > edge + kSoft) return;
    const float fill = std::clamp(-d / kSoft + 1.0f, 0.0f, 1.0f);
    if (fill > 0.0f) {
        const float v = std::clamp((static_cast<float>(y) - (bone.middle - bone.height * 0.5f)) / bone.height, 0.0f, 1.0f);
        const auto grey = static_cast<std::uint32_t>(232.0f - 60.0f * v);
        const auto blue = static_cast<std::uint32_t>(236.0f - 58.0f * v);
        blend(canvas, x, y, 0xff000000u | grey << 16 | grey << 8 | blue, fill);
        return;
    }
    blend(canvas, x, y, 0xff101218, std::clamp((edge - d) / kSoft, 0.0f, 1.0f) * 0.9f);
}

}  // namespace

void draw_bone(Canvas& canvas, float right, float middle, float cap) {
    Bone bone;
    bone.middle = middle;
    bone.height = cap * 0.72f;
    const float width = bone.height * 1.9f;
    bone.knob = bone.height * 0.30f;
    bone.shaft = bone.height * 0.20f;
    bone.knob_off = bone.height * 0.20f;
    bone.left_knob = right - width + bone.knob;
    bone.right_knob = right - bone.knob;
    const float edge = std::max(1.2f, cap / 12.0f);
    const int x0 = static_cast<int>(right - width - bone.knob - 2.0f), x1 = static_cast<int>(right + bone.knob + 2.0f);
    const int y0 = static_cast<int>(middle - bone.height - 2.0f), y1 = static_cast<int>(middle + bone.height + 2.0f);
    for (int y = y0; y <= y1; ++y) {
        for (int x = x0; x <= x1; ++x) shade(canvas, bone, x, y, edge);
    }
}

}  // namespace presentation
