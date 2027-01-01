// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
// The layers' sprites and front tiles, each drawn by the game's own routine and read back.
#include <algorithm>
#include <memory>

#include "core/same_bytes.hpp"
#include "core/word.hpp"
#include "systems/draw_frame.hpp"
#include "systems/draw_tiles.hpp"
#include "systems/scene_draw.hpp"
#include "systems/scene_layers.hpp"

namespace systems {
namespace {

constexpr int kWidth = core::IndexedFrame::kWidth;
constexpr int kPageBytes = 8000;
constexpr int kRowBytes = 0x28;
constexpr int kAt = 16;  // where an element is drawn to be read: whole bytes in, so its picture isn't shifted

std::size_t index(int x, int y, int width) { return static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x); }

// A pixel of the page as frame_from reads its view's rows, by its place in a 320-wide frame: 0 past them.
std::uint8_t page_pixel(const core::Planar& vram, std::size_t at) {
    const auto x = static_cast<int>(at % kWidth);
    const auto y = static_cast<int>(at / kWidth);
    if (y >= kViewHeight) return 0;
    const auto offset = static_cast<std::uint16_t>(y * kRowBytes + x / 8);
    std::uint8_t colour = 0;
    for (int plane = 0; plane < core::Planar::kPlanes; ++plane) colour |= static_cast<std::uint8_t>((vram.at(plane, offset) >> (7 - x % 8) & 1) << plane);
    return colour;
}

// An element drawn by the game's own routine onto black and onto colour 15: where the two agree it's the element's, where they don't it's
// what's behind. So every quirk of how it's drawn is kept. Both on one scratch, its page set each time: the draw reads and writes only
// where it draws, and the scratch's scene has no page begun, so nothing else of it matters. Only the element's own pixels are read.
template <typename Draw>
LayerImage read_element(core::Video& scratch, int width, int height, Draw draw) {
    LayerImage image{width, height, std::vector<std::uint8_t>(index(0, height, width)), std::vector<std::uint8_t>(index(0, height, width))};
    for (int pass = 0; pass < 2; ++pass) {
        const std::uint8_t ground = pass == 0 ? 0 : 0xff;
        for (int plane = 0; plane < core::Planar::kPlanes; ++plane) std::fill_n(&scratch.vram.at(plane, 0), kPageBytes, ground);
        draw(scratch);
        for (int y = 0; y < height; ++y) {
            for (int x = 0; x < width; ++x) {
                const std::uint8_t pixel = page_pixel(scratch.vram, index(kAt + x, kAt + y, kWidth));
                const auto to = index(x, y, width);
                if (pass == 0) image.colour[to] = pixel;
                else image.opaque[to] = image.colour[to] == pixel ? 1 : 0;
            }
        }
    }
    return image;
}

}  // namespace

// The scratch elements are drawn on, with the video's sprites and front tiles: copied when they've changed, looked at once a page
// as the tiles are.
core::Video& LayerImages::scratch(const core::Video& video) {
    if (!scratch_) scratch_ = std::make_shared<core::Video>();
    if (scratch_looked_ == page_) return *scratch_;
    scratch_looked_ = page_;
    if (!core::same_bytes(scratch_->sprites, video.sprites)) scratch_->sprites = video.sprites;
    if (!core::same_bytes(scratch_->sprite_at, video.sprite_at)) scratch_->sprite_at = video.sprite_at;
    if (!core::same_bytes(scratch_->front_tiles, video.front_tiles)) scratch_->front_tiles = video.front_tiles;
    return *scratch_;
}

const LayerImage& LayerImages::sprite(const core::Video& video, const core::ProgramData& data, std::uint16_t frame, bool flipped, std::uint8_t look) {
    const std::uint32_t key = sprite_key(frame, flipped, look);
    const auto found = sprites_.find(key);
    if (found != sprites_.end()) return found->second;
    const int width = (data.byte(core::wrap16(0x7190 + frame * 2)) >> 3) * 8;
    const int height = data.byte(core::wrap16(0x7191 + frame * 2));
    return sprites_[key] = read_element(scratch(video), width, height, [&](core::Video& scratch) {
        draw_sprite(scratch, data, 0, {frame, flipped, kAt, kAt + height, static_cast<SpriteLook>(look)});
    });
}

bool sprite_has_picture(const core::Video& video, const core::ProgramData& data, std::uint16_t frame) {
    return frame < video.sprite_at.size() && (data.byte(core::wrap16(0x7190 + frame * 2)) >> 3) != 0 && data.byte(core::wrap16(0x7191 + frame * 2)) != 0;
}

const LayerImage& LayerImages::front(const core::Video& video, const core::ProgramData& data, std::uint16_t map_byte) {
    const std::uint16_t tile = front_tile_of(data, map_byte);  // not the map byte: which tile that shows is the level's
    const auto found = fronts_.find(tile);
    if (found != fronts_.end()) return found->second;
    return fronts_[tile] = read_element(scratch(video), kTilePixels, kTilePixels, [&](core::Video& scratch) {
        const core::State s;
        const core::ProgramData tiles(scratch.front_tiles.data());
        draw_front_tile(s, data, tiles, scratch.vram, static_cast<std::uint16_t>(kAt / kTilePixels << 8 | kAt / kTilePixels), map_byte);
    });
}

}  // namespace systems
