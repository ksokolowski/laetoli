// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "systems/scene_layers.hpp"
#include "systems/scene_edges.hpp"

#include <algorithm>
#include <cstring>
#include <memory>

#include "core/places.hpp"
#include "core/same_bytes.hpp"
#include "core/scene.hpp"
#include "core/word.hpp"
#include "systems/draw_frame.hpp"
#include "systems/draw_tiles.hpp"
#include "systems/level.hpp"
#include "systems/scene_draw.hpp"
#include "systems/tile_layout.hpp"

namespace systems {
namespace {

constexpr int kWidth = core::IndexedFrame::kWidth;
constexpr int kStatusRows = 23;
constexpr int kCellRows = core::Scene::kCellRows;
constexpr int kCellCols = core::Scene::kCellCols;
constexpr int kRowBytes = 0x28;
constexpr std::uint16_t kAnimates = 0x6988;  // a tile's flag: it animates (cs:430c)
constexpr std::array<std::uint16_t, 3> kPhases{0x6688, 0x6788, 0x6888};  // each phase's frame of a tile

// A pixel's place in a picture `width` wide.
std::size_t index(int x, int y, int width) { return static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x); }


void place(core::IndexedFrame& frame, const LayerImage& image, int left, int top, int bottom_limit) {
    for (int y = 0; y < image.height; ++y) {
        const int py = top + y;
        if (py < 0 || py >= bottom_limit) continue;
        for (int x = 0; x < image.width; ++x) {
            const int px = left + x;
            const auto from = index(x, y, image.width);
            if (px < 0 || px >= kWidth || image.opaque[from] == 0) continue;
            frame.pixels[index(px, py, kWidth)] = image.colour[from];
        }
    }
}

// Where a cell's tile lets the backdrop through: none if it's plain or copied as it is, all if it's only what's behind, else where its
// kind's mask (cs:3c3e) keeps what's behind. Bit 7 of the mask's low byte is the tile's first pixel.
std::array<std::uint8_t, kTileArea> see_through(const core::SceneCell& cell, const core::ProgramData& data) {
    std::array<std::uint8_t, kTileArea> out{};
    const std::uint8_t kind = data.byte(core::wrap16(layout::kTileKinds + cell.tile));
    if (cell.copied || kind == layout::kKindPlain) return out;
    for (int y = 0; y < kTilePixels; ++y) {
        const std::uint16_t mask = kind == layout::kKindBehindOnly ? 0xffff : data.word(core::wrap16(layout::kTileMasks + (kind - layout::kFirstMaskedKind) * layout::kTilePlaneBytes + y * 2));
        for (int x = 0; x < kTilePixels; ++x) {
            const int bit = x < 8 ? 7 - x : 15 - (x - 8);
            out[index(x, y, kTilePixels)] = static_cast<std::uint8_t>(mask >> bit & 1);
        }
    }
    return out;
}

// The backdrop, and how the picture goes on past it by the table alone: widen chooses again by the setting and the place. The
// scaler's margin reaches past it even at the game's size.
void use_backdrop(const core::Video& video, const core::ProgramData& data, LayerImages& images, SceneLayers& out) {
    out.backdrop = images.backdrop(video);
    out.fill = &recipe_for(fill_tables(), "recipes", backdrop_number(data), -1, *out.backdrop);
}

// The tiles, each the tile copy the cell was drawn from, see-through as the cell drew it. A tile showing the backdrop copies it from
// cs:3d84's place, redraw_from less the fine scroll's rows, which the program sets from where the tile is in the view (cs:350c,
// cs:348d). Measured over the demo, the walks and every level's start, it was always the view's own place, so the backdrop is one
// picture fixed to the view.
void add_background(const core::Video& video, const core::ProgramData& data, const core::PageScene& page, LayerImages& images, SceneLayers& out) {
    bool backdrop = false;
    for (int r = 0; r < kCellRows; ++r) {
        for (int c = 0; c < kCellCols; ++c) {
            const core::SceneCell& cell = page.cells[index(c, r, kCellCols)];
            if (!cell.drawn) continue;
            const int col = page.view.camera_col + (c - page.view.wrap_col + kCellCols) % kCellCols;
            const int row = page.view.camera_row + (r - page.view.wrap_row + kCellRows) % kCellRows;
            const Tile& tile = out.tiles[{col, row}] = images.tile(video, data, cell.tile, cell.copied);
            backdrop = backdrop || tile->shows_backdrop;
        }
    }
    if (backdrop) use_backdrop(video, data, images, out);
}

void add_op(const core::Video& video, const core::ProgramData& data, const core::PageScene& page, const core::SceneOp& op, LayerImages& images, SceneLayers& out) {
    if (op.kind == core::SceneOp::Kind::Sprite) {
        const LayerImage& image = images.sprite(video, data, op.frame, op.flipped, op.look);
        out.order.push_back({LayerOp::Kind::Sprite, out.sprites.size()});
        out.sprites.push_back({op.frame, op.flipped, op.look, op.slot, op.left, op.bottom - image.height, &image, op.in_world, op.world_x, op.world_y});
    } else if (op.kind == core::SceneOp::Kind::Front) {
        out.order.push_back({LayerOp::Kind::Front, out.fronts.size()});
        if (op.margin) {  // past the view, either side: from the camera, signed
            const int col = (op.map_position & 0xff) - op.camera_col;
            const int row = (op.map_position >> 8) - op.camera_row;
            out.fronts.push_back({op.map_position, col * kTilePixels, row * kTilePixels - op.fine_y, &images.front(video, data, op.map_byte)});
            return;
        }
        // Where cs:37f7 put it: row and column on from the camera, up by the fine scroll.
        const auto row = static_cast<std::uint8_t>((op.map_position >> 8) - op.camera_row);
        const auto col = static_cast<std::uint8_t>(op.map_position - op.camera_col);
        const int at = row * kTilePixels * kRowBytes + col * 2 - kRowBytes * op.fine_y;
        out.fronts.push_back({op.map_position, (at % kRowBytes) * 8, at / kRowBytes, &images.front(video, data, op.map_byte)});
    } else {
        const int at = core::wrap16(op.at - page.page);
        out.order.push_back({LayerOp::Kind::Pixels, out.pixels.size()});
        out.pixels.push_back({(at % kRowBytes) * 8, at / kRowBytes, op.bits, op.planes});
    }
}

}  // namespace

void add_status(const core::Video& video, const core::ProgramData& data, const core::StatusShown& status, SceneLayers& out) {
    auto scratch = std::make_unique<core::Video>();
    scratch->fonts = video.fonts;
    core::State st;
    st.video = scratch.get();
    draw_status_shown(st, data, status);
    const core::IndexedFrame frame = frame_from(scratch->vram, kViewHeight * kRowBytes, kStatusRows);
    out.status.assign(frame.pixels.begin(), frame.pixels.begin() + static_cast<std::ptrdiff_t>(index(0, kStatusRows, kWidth)));
    out.status_values = status;
}

LayerTile tile_of(const core::Video& video, const core::ProgramData& data, std::uint8_t tile, bool copied) {
    core::SceneCell cell;
    cell.drawn = true;
    cell.copied = copied;
    cell.tile = tile;
    LayerTile out;
    out.see_through = see_through(cell, data);
    out.tile = tile;
    const auto from = static_cast<std::uint16_t>(layout::kTileCopies + tile * layout::kTilePlaneBytes);  // as cs:3d1d copies it
    for (int y = 0; y < kTilePixels; ++y) {
        for (int x = 0; x < kTilePixels; ++x) {
            const auto at = core::wrap16(from + y * 2 + x / 8);
            std::uint8_t colour = 0;
            for (int plane = 0; plane < core::Planar::kPlanes; ++plane) colour |= static_cast<std::uint8_t>((video.vram.at(plane, at) >> (7 - x % 8) & 1) << plane);
            out.colour[index(x, y, kTilePixels)] = colour;
        }
    }
    return out;
}

Tile shared_tile(LayerTile tile) {
    // Its colours, and 0x10 where it's see-through, past the 16, as a colour there means nothing.
    constexpr std::uint64_t kLow7 = 0x7f7f7f7f7f7f7f7fULL, kHigh = 0x8080808080808080ULL, kThroughs = 0x1010101010101010ULL;
    constexpr std::uint64_t kStart = 1469598103934665603ULL, kPrime = 1099511628211ULL;
    std::uint64_t key = kStart;
    for (std::size_t i = 0; i < kTileArea; i += 8) {
        std::uint64_t colour = 0;
        std::uint64_t see = 0;
        std::memcpy(&colour, tile.colour.data() + i, sizeof colour);
        std::memcpy(&see, tile.see_through.data() + i, sizeof see);
        const std::uint64_t nonzero = (((see & kLow7) + kLow7) | see) & kHigh;  // a byte's top bit, where it isn't 0
        const std::uint64_t through = (nonzero >> 7) * 0xff;                     // all its bits
        key = (key ^ ((colour & ~through) | (kThroughs & through))) * kPrime;
        tile.shows_backdrop = tile.shows_backdrop || see != 0;
    }
    tile.key = key | 1;
    return std::make_shared<const LayerTile>(tile);
}

namespace {

constexpr std::size_t kKeptTiles = 512;  // a tile, then whether copied

// The bytes a tile is read from: its copy in each plane, its kind, and its kind's mask if it has one (nothing if not).
LayerImages::TileFrom tile_bytes(const core::Video& video, const core::ProgramData& data, std::uint8_t tile) {
    LayerImages::TileFrom bytes{};
    std::size_t at = 0;
    const auto from = static_cast<std::uint16_t>(layout::kTileCopies + tile * layout::kTilePlaneBytes);
    for (int plane = 0; plane < core::Planar::kPlanes; ++plane) {
        for (int i = 0; i < layout::kTilePlaneBytes; ++i) bytes[at++] = video.vram.at(plane, core::wrap16(from + i));
    }
    const std::uint8_t kind = data.byte(core::wrap16(layout::kTileKinds + tile));
    bytes[at++] = kind;
    if (kind != layout::kKindPlain && kind != layout::kKindBehindOnly) {
        for (int i = 0; i < layout::kTilePlaneBytes; ++i) bytes[at++] = data.byte(core::wrap16(layout::kTileMasks + (kind - layout::kFirstMaskedKind) * layout::kTilePlaneBytes + i));
    }
    return bytes;
}

constexpr std::size_t kBackdropBytes = static_cast<std::size_t>(kBackdropRows) * layout::kRowBytes + 1;  // a plane's

// Whether the backdrop's bytes in the video memory, plane by plane, are `kept`.
bool same_backdrop(const core::Video& video, const std::vector<std::uint8_t>& kept) {
    if (kept.size() != kBackdropBytes * core::Planar::kPlanes) return false;
    for (std::size_t plane = 0; plane < core::Planar::kPlanes; ++plane) {
        if (!core::same_bytes(kept.data() + plane * kBackdropBytes, video.vram.data() + plane * core::Planar::kPlaneBytes + layout::kBackdrop, kBackdropBytes)) return false;
    }
    return true;
}

std::vector<std::uint8_t> backdrop_bytes(const core::Video& video) {
    std::vector<std::uint8_t> bytes(kBackdropBytes * core::Planar::kPlanes);
    for (std::size_t plane = 0; plane < core::Planar::kPlanes; ++plane) {
        std::memcpy(bytes.data() + plane * kBackdropBytes, video.vram.data() + plane * core::Planar::kPlaneBytes + layout::kBackdrop, kBackdropBytes);
    }
    return bytes;
}

bool same_status(const core::StatusShown& a, const core::StatusShown& b) {
    return a.lives == b.lives && a.score == b.score && a.energy == b.energy && a.letters == b.letters && a.score_glyphs == b.score_glyphs;
}

}  // namespace

LayerImages::LayerImages() : tiles_(kKeptTiles) {}


Tile LayerImages::tile(const core::Video& video, const core::ProgramData& data, std::uint8_t tile, bool copied) {
    KeptTile& kept = tiles_[static_cast<std::size_t>(tile) * 2 + (copied ? 1 : 0)];
    if (kept.tile != nullptr && kept.looked == page_) return kept.tile;
    const TileFrom from = tile_bytes(video, data, tile);
    if (kept.tile == nullptr || !core::same_bytes(from.data(), kept.from.data(), from.size())) {
        kept.tile = shared_tile(tile_of(video, data, tile, copied));
        kept.from = from;
    }
    kept.looked = page_;
    return kept.tile;
}

void LayerImages::add_status(const core::Video& video, const core::ProgramData& data, const core::StatusShown& status, SceneLayers& out) {
    if (status_.empty() || !same_status(status, status_of_)) {
        SceneLayers drawn;
        systems::add_status(video, data, status, drawn);
        status_ = std::move(drawn.status);
        status_of_ = status;
    }
    out.status = status_;
    out.status_values = status;
}

Backdrop LayerImages::backdrop(const core::Video& video) {
    if (backdrop_ != nullptr && backdrop_looked_ == page_) return backdrop_;
    if (backdrop_ == nullptr || !same_backdrop(video, backdrop_from_)) {
        const core::IndexedFrame back = frame_from(video.vram, layout::kBackdrop, kBackdropRows);
        backdrop_ = std::make_shared<const std::vector<std::uint8_t>>(back.pixels.begin(), back.pixels.begin() + static_cast<std::ptrdiff_t>(index(0, kBackdropRows, kWidth)));
        backdrop_from_ = backdrop_bytes(video);
    }
    backdrop_looked_ = page_;
    return backdrop_;
}

bool shows(const core::ProgramData& data, std::uint8_t map_byte, std::uint8_t tile) {
    if (tile == map_byte) return true;
    if (data.byte(core::wrap16(kAnimates + map_byte)) == 0) return false;
    for (const std::uint16_t phase : kPhases) {
        if (data.byte(core::wrap16(phase + map_byte)) == tile) return true;
    }
    return false;
}

namespace {

// The view's tiles as the game's own drawing of its cells leaves them, read back from a copy of the video memory: what the tiles
// read from the tile copies are checked against.
std::map<std::pair<int, int>, LayerTile> drawn_tiles(const core::Video& video, const core::ProgramData& data, const core::PageScene& page) {
    auto scratch = std::make_unique<core::Planar>(video.vram);  // the cells draw only into the planes
    draw_scene_cells(page.cells, data, *scratch);
    const core::IndexedFrame copy = frame_from(*scratch, core::Scene::kBackCopy, kCellRows * kTilePixels);
    std::map<std::pair<int, int>, LayerTile> out;
    for (int r = 0; r < kCellRows; ++r) {
        for (int c = 0; c < kCellCols; ++c) {
            const core::SceneCell& cell = page.cells[index(c, r, kCellCols)];
            if (!cell.drawn) continue;
            const int col = page.view.camera_col + (c - page.view.wrap_col + kCellCols) % kCellCols;
            const int row = page.view.camera_row + (r - page.view.wrap_row + kCellRows) % kCellRows;
            LayerTile& tile = out[{col, row}];
            tile.see_through = see_through(cell, data);
            tile.tile = cell.tile;
            for (int y = 0; y < kTilePixels; ++y) {
                for (int x = 0; x < kTilePixels; ++x) tile.colour[index(x, y, kTilePixels)] = copy.pixels[index(c * kTilePixels + x, r * kTilePixels + y, kWidth)];
            }
        }
    }
    return out;
}

}  // namespace

int tiles_unlike_map(const core::Video& video, const core::ProgramData& data, std::uint16_t page_at, const MapAt& map) {
    const core::PageScene* page = video.scene.of_page(page_at);
    if (page == nullptr) return -1;
    const std::map<std::pair<int, int>, LayerTile> tiles = drawn_tiles(video, data, *page);
    int unlike = 0;
    for (int r = 0; r < kCellRows; ++r) {
        for (int c = 0; c < kCellCols; ++c) {
            const core::SceneCell& cell = page->cells[index(c, r, kCellCols)];
            if (!cell.drawn) continue;
            const int col = page->view.camera_col + (c - page->view.wrap_col + kCellCols) % kCellCols;
            const int row = page->view.camera_row + (r - page->view.wrap_row + kCellRows) % kCellRows;
            const LayerTile& drawn = tiles.at({col, row});
            const LayerTile made = tile_of(video, data, cell.tile, cell.copied);
            bool same = (cell.copied || shows(data, map(col, row), cell.tile)) && made.see_through == drawn.see_through;
            for (std::size_t i = 0; i < kTileArea && same; ++i) same = drawn.see_through[i] != 0 || made.colour[i] == drawn.colour[i];
            unlike += same ? 0 : 1;
        }
    }
    return unlike;
}

namespace {

// Each animated map byte in the view, and the frame the view shows it in.
std::map<std::uint8_t, std::uint8_t> frames_in_view(const core::ProgramData& data, const MapAt& map, const SceneLayers& layers) {
    std::map<std::uint8_t, std::uint8_t> out;
    for (const auto& [where, tile] : layers.tiles) {
        const std::uint8_t on_map = map(where.first, where.second);
        if (data.byte(core::wrap16(kAnimates + on_map)) != 0) out[on_map] = tile->tile;
    }
    return out;
}

}  // namespace

namespace {

// Where a picture `size` long starts, from the game's view `game` long at `view`: centred on it, then within [0, extent), the view
// still inside. As an offset from the view.
int pan_for(int view, int game, int size, int extent) {
    int start = view - (size - game) / 2;
    start = std::max(std::min(start, extent - size), 0);
    return std::clamp(start, view + game - size, view) - view;
}

// A picture `area` around the game's view at (view_x, view_y): its size, and its top left from the view.
struct PicturePan {
    int wide = 0;
    int tall = 0;
    int pan_x = 0;
    int pan_y = 0;
};

PicturePan pan_picture(const PictureArea& area, int view_x, int view_y) {
    PicturePan pan;
    pan.wide = std::max(area.wide, core::IndexedFrame::kWidth);
    pan.tall = std::max(area.tall, kViewHeight);
    pan.pan_x = pan_for(view_x, core::IndexedFrame::kWidth, pan.wide, area.columns * kTilePixels);
    pan.pan_y = pan_for(view_y, kViewHeight, pan.tall, area.rows * kTilePixels);
    return pan;
}

// Where a picture bigger than the map across or down starts, as an offset from the game's view: the spare past the edge whose lines
// go on more (the level 10 arena's bricks on the left, not its minotaur wall on the right), or split if they're even.
int spare_where(int view, int extent, int size, int before, int after) {
    const int spare = size - extent;
    const int start = before > after ? -spare : after > before ? 0 : -spare / 2;
    return start - view;
}

}  // namespace

namespace {

using Frames = std::map<std::uint8_t, std::uint8_t>;  // an animated map byte's frame in the view

// Where a picture's tiles past the page's come from.
struct FromMap {
    const core::Video& video;
    const core::ProgramData& data;
    const MapAt& map;
    const PictureArea& area;
    LayerImages& images;
};

// The map's tiles in `in` and the camera's reach that aren't there yet.
void add_map_tiles(const FromMap& from, const Frames& frame_of, const Span& in, SceneLayers& out) {
    for (int row = std::max(in.top, 0); row <= std::min(in.bottom, from.area.rows - 1); ++row) {
        for (int col = std::max(in.left, 0); col <= std::min(in.right, from.area.columns - 1); ++col) {
            if (out.tiles.count({col, row}) != 0) continue;
            const std::uint8_t on_map = from.map(col, row);
            const auto frame = frame_of.find(on_map);
            out.tiles[{col, row}] = from.images.tile(from.video, from.data, frame != frame_of.end() ? frame->second : on_map);
        }
    }
}

// The map's tiles in the picture and the camera's reach that the page didn't draw.
void add_map_tiles(const FromMap& from, SceneLayers& out) { add_map_tiles(from, frames_in_view(from.data, from.map, out), span_of(out), out); }

// The tiles a span's chunks are made from: every chunk it touches, and a tile more all round for their margins.
Span chunks_of(const Span& in) {
    const auto first = [](int tile) { return (tile >= 0 ? tile / kChunkTiles : -((-tile + kChunkTiles - 1) / kChunkTiles)) * kChunkTiles; };
    return {first(in.left) - 1, first(in.right) + kChunkTiles, first(in.top) - 1, first(in.bottom) + kChunkTiles};
}

// A map smaller than the picture is all in it already: the spare goes where the map goes on.
void place_spare(const PictureArea& area, SceneLayers& out) {
    const int columns = area.columns;
    const int rows = area.rows;
    if (columns * kTilePixels < out.wide) {
        const Span in = span_of(out);
        const auto from_left = [](int row, int k) { return std::make_pair(k, row); };
        const auto from_right = [columns](int row, int k) { return std::make_pair(columns - 1 - k, row); };
        const int first = std::max(in.top, 0);
        const int last = std::min(in.bottom, rows - 1);
        out.pan_x = spare_where(out.view_x, columns * kTilePixels, out.wide, patterned(out, first, last, from_left), patterned(out, first, last, from_right));
    }
    if (rows * kTilePixels < out.tall) {
        const Span in = span_of(out);
        const auto from_top = [](int col, int k) { return std::make_pair(col, k); };
        const auto from_bottom = [rows](int col, int k) { return std::make_pair(col, rows - 1 - k); };
        const int first = std::max(in.left, 0);
        const int last = std::min(in.right, columns - 1);
        out.pan_y = spare_where(out.view_y, rows * kTilePixels, out.tall, patterned(out, first, last, from_top), patterned(out, first, last, from_bottom));
    }
}

// A picture row `y` pixels from the view's top that's black from side to side: map tiles all across (a row past the map is for the
// edges to fill), each pixel a black colour, its own or the backdrop's through it.
bool black_row(const SceneLayers& out, std::uint16_t black, int y) {
    const int wy = out.view_y + y;
    const int row = floor16(wy);
    for (int x = out.pan_x; x < out.pan_x + out.wide; ++x) {
        const int wx = out.view_x + x;
        const auto found = out.tiles.find({floor16(wx), row});
        if (found == out.tiles.end()) return false;
        const auto at = static_cast<std::size_t>((wy - row * kTilePixels) * kTilePixels + wx - floor16(wx) * kTilePixels);
        const bool through = found->second->see_through[at] != 0;
        const std::uint8_t backdrop = out.backdrop == nullptr ? 0 : filled_index(*out.backdrop, *out.fill, x, y);
        if ((black >> ((through ? backdrop : found->second->colour[at]) & 0xf) & 1) == 0) return false;
    }
    return true;
}

// A taller picture, centred and kept on the map, can show only black past a room's floor: under level 1's first cave, tile 0x7e from
// row 11, the gap down to the hills, which the game's view never shows. Black rows at its foot go above the view instead, or at its
// head below, so the view still meets the bar.
void off_black(SceneLayers& out, std::uint16_t colours) {
    const int above = -out.pan_y;
    const int below = out.pan_y + out.tall - kViewHeight;
    int black = 0;
    while (black < below && black_row(out, colours, kViewHeight + below - 1 - black)) ++black;
    if (black > 0) {
        out.pan_y -= black;
        return;
    }
    while (black < above && black_row(out, colours, black - above)) ++black;
    out.pan_y += black;
}

// The backdrop if a tile shows it, and its recipe by the setting and the place the view's centre is in.
void read_backdrop_if_seen(const core::Video& video, const core::ProgramData& data, const PictureArea& area, LayerImages& images, SceneLayers& out) {
    if (out.backdrop == nullptr) {
        const bool seen = std::any_of(out.tiles.begin(), out.tiles.end(), [](const auto& tile) { return tile.second->shows_backdrop; });
        if (!seen) return;
        use_backdrop(video, data, images, out);
    }
    const FillTables& t = fill_tables();
    const int level = data.byte(core::place::kLevelNumber) + 1;
    images.last_place = place_for(t, level, out.view_x + kWidth / 2, out.view_y + kViewHeight / 2, images.last_place);
    out.fill = &recipe_for(t, area.backdrop_fill, backdrop_number(data), images.last_place, *out.backdrop);
}

}  // namespace

std::uint16_t black_colours(const std::vector<std::uint8_t>& palette) {
    constexpr std::uint8_t kDarkest = 4;
    std::uint16_t out = 0;
    for (std::size_t c = 0; c < 16 && c * 3 + 2 < palette.size(); ++c) {
        if (palette[c * 3] <= kDarkest && palette[c * 3 + 1] <= kDarkest && palette[c * 3 + 2] <= kDarkest) out = static_cast<std::uint16_t>(out | 1u << c);
    }
    return out;
}

void widen(const core::Video& video, const core::ProgramData& data, const MapAt& map, const PictureArea& area, SceneLayers& out, LayerImages& images, MapNeighbours* kept) {
    const PicturePan pan = pan_picture(area, out.view_x, out.view_y);
    out.wide = pan.wide;
    out.tall = pan.tall;
    out.pan_x = pan.pan_x;
    out.pan_y = pan.pan_y;
    const FromMap from{video, data, map, area, images};
    const Span room = chunks_of(span_of(out));  // all the picture will have, but the edges past the map
    out.tiles.cover(room.left, room.top, room.right, room.bottom);
    if (out.wide == kWidth && out.tall == kViewHeight) {
        add_map_tiles(from, frames_in_view(data, map, out), chunks_of(span_of(out)), out);
        read_backdrop_if_seen(video, data, area, images, out);
        return;
    }
    add_map_tiles(from, out);
    place_spare(area, out);
    read_backdrop_if_seen(video, data, area, images, out);
    off_black(out, area.black);
    add_map_tiles(from, out);  // the rows it moved to
    const Frames frame_of = frames_in_view(data, map, out);  // before the edges: every tile is on the map still
    const Span in = span_of(out);
    if (in.left < 0 || in.top < 0 || in.right >= area.columns || in.bottom >= area.rows) {
        MapNeighbours own;
        MapNeighbours& next = kept != nullptr ? *kept : own;
        if (in.top < 0 && !next.read) next = map_neighbours(map, area.columns, area.rows);
        continue_past_edges(out, in, area.columns, area.rows, {video, data, map, next, images});
    }
    add_map_tiles(from, frame_of, chunks_of(in), out);
    read_backdrop_if_seen(video, data, area, images, out);
}

void reach_ahead(const core::Video& video, const core::ProgramData& data, const MapAt& map, const PictureArea& area, int chunks, SceneLayers& out, LayerImages& images) {
    const Span own = chunks_of(span_of(out));
    const int more = chunks * kChunkTiles;
    const Span ahead{own.left - more, own.right + more, own.top - more, own.bottom + more};
    Frames frame_of;  // the view's animated tiles' frames, from those on the map: past it, a map byte is no tile's
    for (const auto& [where, tile] : out.tiles) {
        if (where.first < 0 || where.second < 0 || where.first >= area.columns || where.second >= area.rows) continue;
        const std::uint8_t on_map = map(where.first, where.second);
        if (data.byte(core::wrap16(kAnimates + on_map)) != 0) frame_of[on_map] = tile->tile;
    }
    out.tiles.cover(ahead.left, ahead.top, ahead.right, ahead.bottom);
    add_map_tiles({video, data, map, area, images}, frame_of, ahead, out);
}

core::SpawnView view_surplus(const SceneLayers& layers) {
    const auto whole_tiles = [](int pixels) { return (pixels + kTilePixels - 1) / kTilePixels; };
    return {whole_tiles(-layers.pan_x), whole_tiles(layers.pan_x + layers.wide - core::IndexedFrame::kWidth), whole_tiles(-layers.pan_y),
            whole_tiles(layers.pan_y + layers.tall - kViewHeight)};
}

bool scene_layers(const core::Video& video, const core::ProgramData& data, std::uint16_t page_at, LayerImages& images, SceneLayers& out) {
    const core::PageScene* page = video.scene.of_page(page_at);
    if (page == nullptr) return false;
    out = SceneLayers{};
    out.view_x = page->view.camera_col * kTilePixels;
    out.view_y = page->view.camera_row * kTilePixels + core::signed_byte(page->view.fine_y);
    out.shake = static_cast<std::uint8_t>(page->view.shake);
    images.next_page();
    add_background(video, data, *page, images, out);
    for (const core::SceneOp& op : page->ops) add_op(video, data, *page, op, images, out);
    images.add_status(video, data, video.scene.status, out);
    return true;
}

core::IndexedFrame compose(const SceneLayers& layers) {
    core::IndexedFrame frame;
    for (int y = layers.shake; y < kViewHeight; ++y) {
        const int wy = layers.view_y + y - layers.shake;
        for (int x = 0; x < kWidth; ++x) {
            const int wx = layers.view_x + x;
            const auto tile = layers.tiles.find({wx >> 4, wy >> 4});
            if (tile == layers.tiles.end()) continue;
            const std::size_t at = index(wx & 15, wy & 15, kTilePixels);
            const bool behind = tile->second->see_through[at] != 0;
            frame.pixels[index(x, y, kWidth)] = behind ? (*layers.backdrop)[index(x, y - layers.shake, kWidth)] : tile->second->colour[at];
        }
    }
    for (const LayerOp& op : layers.order) {
        if (op.kind == LayerOp::Kind::Sprite) {
            const LayerSprite& s = layers.sprites[op.index];
            place(frame, *s.image, s.left, s.top, kViewHeight);
        } else if (op.kind == LayerOp::Kind::Front) {
            const LayerFront& f = layers.fronts[op.index];
            place(frame, *f.image, f.x, f.y, kViewHeight);
        } else {
            const LayerPixels& p = layers.pixels[op.index];
            for (int bit = 0; bit < 8; ++bit) {
                if ((p.bits >> (7 - bit) & 1) != 0) frame.pixels[index(p.x + bit, p.y, kWidth)] |= p.planes;
            }
        }
    }
    std::copy(layers.status.begin(), layers.status.end(), frame.pixels.begin() + static_cast<std::ptrdiff_t>(index(0, kViewHeight, kWidth)));
    return frame;
}

int layers_differ(const core::Video& real, const core::ProgramData& data, std::uint16_t page, LayerImages& images) {
    constexpr int kDrawnRows = 199;  // the game never draws the last
    SceneLayers layers;
    if (!scene_layers(real, data, page, images, layers)) return -2;
    const core::IndexedFrame mine = compose(layers);
    const core::IndexedFrame theirs = frame_from(real.vram, page, kDrawnRows);
    for (int i = 0; i < kDrawnRows * kWidth; ++i) {
        if (mine.pixels[static_cast<std::size_t>(i)] != theirs.pixels[static_cast<std::size_t>(i)]) return i;
    }
    return -1;
}

}  // namespace systems
