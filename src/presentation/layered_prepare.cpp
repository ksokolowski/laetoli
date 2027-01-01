// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include <algorithm>
#include <array>
#include <utility>
#include <vector>

#include "presentation/layered.hpp"
#include "presentation/layered_chunks.hpp"

namespace presentation {
namespace {

constexpr int kWidth = core::IndexedFrame::kWidth;
using systems::kViewHeight;

// How far a chunk is outside `in` (first column and row, one past the last), in rings, and which way: each -1, 0 or 1.
struct Outside {
    int ring = 0;
    int dx = 0;
    int dy = 0;
};

Outside outside(const std::array<int, 4>& in, int cx, int cy) {
    Outside o;
    o.dx = cx < in[0] ? -1 : cx >= in[2] ? 1 : 0;
    o.dy = cy < in[1] ? -1 : cy >= in[3] ? 1 : 0;
    o.ring = std::max({in[0] - cx, cx - in[2] + 1, in[1] - cy, cy - in[3] + 1, 0});
    return o;
}

}  // namespace

bool LayeredPicture::prepare(const systems::SceneLayers& layers, const core::IndexedFrame& page, const std::vector<std::uint8_t>& palette, const PictureStyle& style, const Placement& at, const StatusHud& hud,
                             int most) {
    forget_if_changed(palette, style);
    same_page(layers);
    const int s = style_scale(style);
    const int side = kChunkPixels * s;
    const std::array<int, 4> range{first_chunk(at.origin_x, side), first_chunk(at.origin_y, side), first_chunk(at.origin_x + layers.wide * s - 1, side) + 1,
                                   first_chunk(at.origin_y + (layers.tall - layers.shake) * s - 1, side) + 1};
    std::vector<Wanted> wanted = find_chunks(layers, range);
    const bool more_chunks = wanted.size() > static_cast<std::size_t>(most);
    if (more_chunks) wanted.resize(static_cast<std::size_t>(most));
    const bool made_chunks = !wanted.empty();
    if (made_chunks) make_chunks(wanted, palette, style);
    if (more_chunks) found_.keys.clear();  // not all of them kept: found again for the next picture
    if (more_chunks) return false;
    // The backdrop is as much as every chunk: a call of its own.
    const int beside = layers.wide - kWidth;
    const int over = layers.tall - kViewHeight;
    if (layers.backdrop != nullptr && !(found_.backdrop && beside == backdrop_beside_ && over == backdrop_over_)) {
        if (made_chunks) return false;
        const std::uint64_t before = backdrops_made_;
        backdrop(layers.backdrop, *layers.fill, beside, over, palette, style);
        found_.backdrop = true;
        if (backdrops_made_ != before) return false;
    }
    int left = most - static_cast<int>(wanted.size());
    for (const systems::LayerOp& op : layers.order) {
        if (op.kind == systems::LayerOp::Kind::Pixels) continue;
        const bool sprite = op.kind == systems::LayerOp::Kind::Sprite;
        const systems::LayerImage& image = sprite ? *layers.sprites[op.index].image : *layers.fronts[op.index].image;
        if (elements_.find(&image) != elements_.end() || banners_.find(&image) != banners_.end()) continue;
        if (left-- <= 0) return false;
        if (sprite) {
            sprite_element(layers.sprites[op.index], palette, style, hud);
        } else {
            element(image, palette, style);
        }
    }
    if (left <= 0) return false;
    status(page, layers, hud, palette, style);
    return true;
}

void LayeredPicture::consider_ahead(int cx, int cy, const std::array<int, 4>& in, std::pair<int, int> toward, std::vector<AheadChunk>& found) {
    const Outside o = outside(in, cx, cy);
    if (o.ring == 0) return;
    const NearTiles near = near_tiles(ahead_tiles_, cx, cy);
    if (std::any_of(near.begin(), near.end(), [](const systems::LayerTile* t) { return t == nullptr; })) return;
    const ChunkKey key = keys_.key(near, ahead_tiles_, cx, cy);
    if (chunks_.count(key) != 0) return;
    if (std::any_of(found.begin(), found.end(), [key](const AheadChunk& c) { return c.wanted.first == key; })) return;
    const bool on_the_way = (toward.first != 0 && o.dx == toward.first) || (toward.second != 0 && o.dy == toward.second);
    found.push_back({o.ring * 2 + (on_the_way ? 0 : 1), {key, near}});
}

int LayeredPicture::prepare_ahead(const systems::Tiles& tiles, int ring, std::pair<int, int> toward, int most) {
    if (found_.keys.empty() || palette_.empty() || most <= 0) return 0;
    const std::array<int, 4>& in = found_.chunks;
    const std::array<int, 4> out{in[0] - ring, in[1] - ring, in[2] + ring, in[3] + ring};
    ahead_tiles_.fill(tiles, out[0] * kChunkTiles - 1, out[1] * kChunkTiles - 1, (out[2] - out[0]) * kChunkTiles + 2, (out[3] - out[1]) * kChunkTiles + 2);
    std::vector<AheadChunk> found;
    for (int cy = out[1]; cy < out[3]; ++cy) {
        for (int cx = out[0]; cx < out[2]; ++cx) consider_ahead(cx, cy, in, toward, found);
    }
    std::stable_sort(found.begin(), found.end(), [](const AheadChunk& a, const AheadChunk& b) { return a.order < b.order; });
    if (found.size() > static_cast<std::size_t>(most)) found.resize(static_cast<std::size_t>(most));
    if (found.empty()) return 0;
    std::vector<Wanted> wanted;
    wanted.reserve(found.size());
    for (const AheadChunk& c : found) wanted.push_back(c.wanted);
    make_chunks(wanted, palette_, style_);
    for (const Wanted& w : wanted) {
        Chunk& made = chunks_.at(w.first);
        made.ahead = true;
        made.used = turn_;  // as new as the last picture's, so not the first a budget lets go
    }
    made_ahead_ += wanted.size();
    return static_cast<int>(wanted.size());
}

bool LayeredPicture::prepare_sprite_ahead(const systems::LayerImage& image) {
    if (palette_.empty() || elements_.find(&image) != elements_.end()) return false;
    element(image, palette_, style_);
    Element& made = elements_.at(&image);
    made.ahead = true;
    ++sprites_made_ahead_;
    return true;
}

}  // namespace presentation
