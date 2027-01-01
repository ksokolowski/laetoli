// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "presentation/layered_chunks.hpp"

#include "presentation/colour_look.hpp"

#include <algorithm>
#include <cstring>

#include "presentation/enhance/upscale.hpp"
#include "presentation/layered_draw.hpp"

namespace presentation {
namespace {

using systems::kTilePixels;

std::size_t index(int x, int y, int width) { return static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x); }

// A chunk's pixel at (x, y) of its picture, margin included.
std::uint16_t chunk_pixel(const NearTiles& near, int x, int y) {
    const auto tile_at = [&](int px, int py) { return near[index((px + kTilePixels) >> 4, (py + kTilePixels) >> 4, kAround)]; };
    int px = x - kMargin;  // from the chunk's corner
    int py = y - kMargin;
    const systems::LayerTile* tile = tile_at(px, py);
    if (tile == nullptr && (px < 0 || px >= kChunkPixels || py < 0 || py >= kChunkPixels)) {
        px = std::clamp(px, 0, kChunkPixels - 1);
        py = std::clamp(py, 0, kChunkPixels - 1);
        tile = tile_at(px, py);
    }
    if (tile == nullptr) return 0;
    const std::size_t at = index(px & 15, py & 15, kTilePixels);
    return tile->see_through[at] != 0 ? kSeeThrough : tile->colour[at];
}

}  // namespace

NearTiles near_tiles(const LayeredPictureTiles& tiles, int cx, int cy) {
    NearTiles near{};
    for (int ty = 0; ty < kAround; ++ty) {
        for (int tx = 0; tx < kAround; ++tx) near[index(tx, ty, kAround)] = tiles.at(cx * kChunkTiles + tx - 1, cy * kChunkTiles + ty - 1);
    }
    return near;
}

std::vector<std::uint16_t> chunk_pixels(const NearTiles& near) {
    std::vector<std::uint16_t> pixels(index(0, kChunkSide, kChunkSide));
    for (int y = 0; y < kChunkSide; ++y) {
        for (int x = 0; x < kChunkSide; ++x) pixels[index(x, y, kChunkSide)] = chunk_pixel(near, x, y);
    }
    return pixels;
}

std::uint64_t chunk_key(const NearTiles& near, const LayeredPictureTiles& tiles, int cx, int cy) {
    std::uint64_t key = 1469598103934665603ULL;
    for (int ty = 1; ty < kAround - 1; ++ty) {
        for (int tx = 1; tx < kAround - 1; ++tx) key = mixed(key, tiles.key(cx * kChunkTiles + tx - 1, cy * kChunkTiles + ty - 1));
    }
    for (int y = 0; y < kChunkSide; ++y) {
        const bool inside = y >= kMargin && y < kMargin + kChunkPixels;
        for (int x = 0; x < kChunkSide; x = inside && x == kMargin - 1 ? kMargin + kChunkPixels : x + 1) key = mixed(key, chunk_pixel(near, x, y));
    }
    return key;
}

std::uint64_t ChunkKeys::key(const NearTiles& near, const LayeredPictureTiles& tiles, int cx, int cy) {
    constexpr std::size_t kMost = 8192;
    std::uint64_t from = 1469598103934665603ULL;
    for (const systems::LayerTile* tile : near) from = mixed(from, tile != nullptr ? tile->key : 0);
    const auto found = by_tiles_.find(from);
    if (found != by_tiles_.end()) return found->second;
    if (by_tiles_.size() >= kMost) by_tiles_.clear();
    return by_tiles_[from] = chunk_key(near, tiles, cx, cy);
}

void LayeredPictureTiles::fill(const systems::Tiles& tiles, int first_col, int first_row, int cols, int rows) {
    col_ = first_col;
    row_ = first_row;
    cols_ = cols;
    rows_ = rows;
    at_.assign(index(0, rows, cols), nullptr);
    for (const auto& [where, tile] : tiles) {
        const int c = where.first - col_;
        const int r = where.second - row_;
        if (c >= 0 && r >= 0 && c < cols_ && r < rows_) at_[index(c, r, cols_)] = tile.get();
    }
}

// A picture with a margin all round, upscaled, and the margin cut off again.
Picture upscaled_inner(const std::vector<std::uint8_t>& rgba, int width, int height, int scale, const std::string& profile) {
    std::vector<std::uint8_t> big;
    if (colour_look().dither != 0) {
        std::vector<std::uint8_t> smoothed = rgba;
        smooth_dither(smoothed, width, height, colour_look().dither);
        big = enhance::upscale_rgba(smoothed, width, height, scale, profile);
    } else {
        big = enhance::upscale_rgba(rgba, width, height, scale, profile);
    }
    const int bw = width * scale;
    Picture out{(width - 2 * kMargin) * scale, (height - 2 * kMargin) * scale, {}};
    out.rgba.resize(index(0, out.height, out.width) * 4);
    for (int y = 0; y < out.height; ++y) {
        const auto from = big.begin() + static_cast<std::ptrdiff_t>(index(kMargin * scale, y + kMargin * scale, bw) * 4);
        std::copy(from, from + static_cast<std::ptrdiff_t>(out.width) * 4, out.rgba.begin() + static_cast<std::ptrdiff_t>(index(0, y, out.width) * 4));
    }
    return out;
}

// A picture of indexed pixels, kSeeThrough's transparent.
std::vector<std::uint8_t> rgba_of(const std::vector<std::uint16_t>& pixels, const std::vector<std::uint8_t>& palette) {
    std::vector<std::uint8_t> rgba(pixels.size() * 4, 0);
    for (std::size_t i = 0; i < pixels.size(); ++i) {
        if (pixels[i] == kSeeThrough) continue;
        const Rgba c = colour_of(static_cast<std::uint8_t>(pixels[i]), palette);
        std::copy(c.begin(), c.end(), rgba.begin() + static_cast<std::ptrdiff_t>(i * 4));
    }
    return rgba;
}

LayeredChunk made_chunk(const NearTiles& near, const std::vector<std::uint8_t>& palette, const PictureStyle& style) {
    const std::vector<std::uint16_t> pixels = chunk_pixels(near);
    LayeredChunk made;
    made.opaque = std::find(pixels.begin(), pixels.end(), kSeeThrough) == pixels.end();
    made.picture = upscaled_inner(rgba_of(pixels, palette), kChunkSide, kChunkSide, style_scale(style), style.profile);
    if (!made.opaque) find_runs(made.picture, made.runs, made.row_runs);
    return made;
}

void find_runs(const Picture& picture, std::vector<LayeredPictureRun>& runs, std::vector<std::size_t>& row_runs) {
    using Kind = LayeredPictureRun::Kind;
    for (int y = 0; y < picture.height; ++y) {
        row_runs.push_back(runs.size());
        for (int x = 0; x < picture.width; ++x) {
            const std::uint8_t alpha = picture.rgba[index(x, y, picture.width) * 4 + 3];
            const Kind kind = alpha == 0 ? Kind::Clear : alpha == 0xff ? Kind::Solid : Kind::Part;
            if (x > 0 && runs.back().kind == kind) {
                runs.back().to = x + 1;
            } else {
                runs.push_back({x, x + 1, kind});
            }
        }
    }
    row_runs.push_back(runs.size());
}

void draw_runs(const RowAt& at, const LayeredPictureRun* run, const LayeredPictureRun* end, int first, int last) {
    using Kind = LayeredPictureRun::Kind;
    for (; run != end; ++run) {
        const int from = std::max(run->from, first);
        const int to = std::min(run->to, last);
        if (from >= to) continue;
        const auto start = static_cast<std::size_t>(from - first) * 4;
        const auto bytes = static_cast<std::size_t>(to - from) * 4;
        std::memcpy(at.canvas + start, (run->kind == Kind::Solid ? at.chunk : at.backdrop) + start, bytes);
        if (run->kind != Kind::Part) continue;
        for (std::size_t i = start; i < start + bytes; i += 4) {
            for (std::size_t c = i; c < i + 3; ++c) at.canvas[c] = blended(at.chunk[c], at.canvas[c], at.chunk[i + 3]);
        }
    }
}

}  // namespace presentation
