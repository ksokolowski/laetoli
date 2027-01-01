// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

#include "presentation/picture.hpp"
#include "systems/scene_layers.hpp"

namespace presentation {

// A layered picture's background in chunks of tiles: finding a chunk's tiles, its key and its pixels, and drawing a see-through one
// over the backdrop.

inline constexpr int kChunkTiles = systems::kChunkTiles;
inline constexpr int kChunkPixels = kChunkTiles * systems::kTilePixels;
// The first of the chunks reaching `from` and on, `side` long each.
inline int first_chunk(int from, int side) { return from >= 0 ? from / side : -((-from + side - 1) / side); }
inline constexpr int kMargin = 2;  // what a scaler reads past a pixel: an element's edges come out as if it stood among its neighbours
inline constexpr int kChunkSide = kChunkPixels + 2 * kMargin;
inline constexpr int kAround = kChunkTiles + 2;  // a chunk's tiles across, with one more each side for the margin
inline constexpr std::uint16_t kSeeThrough = 0x100;  // a chunk pixel the backdrop shows through

inline std::uint64_t mixed(std::uint64_t h, std::uint64_t v) { return (h ^ v) * 1099511628211ULL; }

// One channel of a part-clear pixel over what's behind it, as a picture is blended over another.
inline std::uint8_t blended(unsigned src, unsigned dst, unsigned alpha) { return static_cast<std::uint8_t>((src * alpha + dst * (255 - alpha) + 127) / 255); }

// A row's run of a see-through chunk's pixels: all clear, all solid, or each part clear.
struct LayeredPictureRun {
    enum class Kind : std::uint8_t { Clear, Solid, Part };
    int from = 0;
    int to = 0;
    Kind kind = Kind::Clear;
};

// A picture's tiles by map column and row, for its chunks to find theirs without searching: null where there's none.
class LayeredPictureTiles {
public:
    void fill(const systems::Tiles& tiles, int first_col, int first_row, int cols, int rows);
    // What the tile there shows, as a number: 0 if there's none.
    std::uint64_t key(int col, int row) const {
        const systems::LayerTile* tile = at(col, row);
        return tile != nullptr ? tile->key : 0;
    }
    const systems::LayerTile* at(int col, int row) const {
        const int c = col - col_;
        const int r = row - row_;
        return c < 0 || r < 0 || c >= cols_ || r >= rows_ ? nullptr : at_[static_cast<std::size_t>(r) * static_cast<std::size_t>(cols_) + static_cast<std::size_t>(c)];
    }

private:
    int col_ = 0;
    int row_ = 0;
    int cols_ = 0;
    int rows_ = 0;
    std::vector<const systems::LayerTile*> at_;
};

using NearTiles = std::array<const systems::LayerTile*, static_cast<std::size_t>(kAround * kAround)>;

// The tiles a chunk's pixels come from: its own and one more each side, for the margin; null where there's none.
NearTiles near_tiles(const LayeredPictureTiles& tiles, int cx, int cy);

// A chunk's pixels with its margin, kChunkSide square. Inside the chunk a missing tile is black, as on the page; in the margin, the
// chunk's own edge.
std::vector<std::uint16_t> chunk_pixels(const NearTiles& near);

// What a chunk shows, as a number: its own tiles by what's in each, its margin by its pixels, as a missing neighbour's are its own
// edge's. Equal keys, equal pixels; no pixel inside need be made to find it.
std::uint64_t chunk_key(const NearTiles& near, const LayeredPictureTiles& tiles, int cx, int cy);

// chunk_key, remembered by the tiles it was found from: the same 36 tiles in the same places have the same key, and a page has
// mostly the chunks the last had, so their margins needn't be read again.
class ChunkKeys {
public:
    std::uint64_t key(const NearTiles& near, const LayeredPictureTiles& tiles, int cx, int cy);

private:
    std::unordered_map<std::uint64_t, std::uint64_t> by_tiles_;
};

// A picture with kMargin all round, upscaled, and the margin cut off again.
Picture upscaled_inner(const std::vector<std::uint8_t>& rgba, int width, int height, int scale, const std::string& profile);

// A picture of indexed pixels, kSeeThrough's transparent.
std::vector<std::uint8_t> rgba_of(const std::vector<std::uint16_t>& pixels, const std::vector<std::uint8_t>& palette);

// A chunk upscaled, as a layered picture keeps it.
struct LayeredChunk {
    Picture picture;
    bool opaque = true;  // no backdrop shows through it
    std::vector<LayeredPictureRun> runs;  // a see-through one's, row by row
    std::vector<std::size_t> row_runs;  // where each row's begin, and one past the last
    std::uint64_t used = 0;  // the turn that last placed it
    bool ahead = false;      // made before a picture showed it, and none has yet
};

// The chunk those tiles show, in the palette's colours at the style's scale.
LayeredChunk made_chunk(const NearTiles& near, const std::vector<std::uint8_t>& palette, const PictureStyle& style);

// Each row's runs of clear, solid and part-clear pixels, by their alpha.
void find_runs(const Picture& picture, std::vector<LayeredPictureRun>& runs, std::vector<std::size_t>& row_runs);

// A row of the canvas, the chunk and the backdrop under it, each from the same column.
struct RowAt {
    std::uint8_t* canvas;
    const std::uint8_t* chunk;
    const std::uint8_t* backdrop;
};

// A row's runs from column `first` to `last` of the chunk: the clear copied from the backdrop, the solid from the chunk, and the
// part-clear the backdrop with the chunk blended over it.
void draw_runs(const RowAt& at, const LayeredPictureRun* run, const LayeredPictureRun* end, int first, int last);

}  // namespace presentation
