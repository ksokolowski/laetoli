// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "core/planar.hpp"
#include "core/program_data.hpp"
#include "core/state.hpp"
#include "core/video.hpp"
#include "systems/backdrop_fill.hpp"
#include "systems/scene_tiles.hpp"

namespace systems {

// A level's page as layers, what Enhanced draws from: each part placed by itself, so the camera and sprites can move between frames and
// each part be upscaled alone. Composed at 320 they're the page, byte for byte (app/scene_check).

inline constexpr int kViewHeight = 176;  // rows of the view, then the status bar to row 199
inline constexpr int kChunkTiles = 4;  // Enhanced upscales the background in squares of this many tiles a side, each with its neighbours' edges

// A level's backdrop as layers hold it, kBackdropRows of 320: null for none.
using Backdrop = std::shared_ptr<const std::vector<std::uint8_t>>;

// A picture of an element: colours, and where it's its own rather than what's behind it.
struct LayerImage {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> colour;
    std::vector<std::uint8_t> opaque;  // 1 where the element is
};

struct LayerSprite {
    std::uint16_t frame = 0;
    bool flipped = false;
    std::uint8_t look = 0;
    std::uint16_t slot = 0xffff;
    int left = 0;  // on the page, as drawn
    int top = 0;
    const LayerImage* image = nullptr;
    bool in_world = false;  // and its record's place in the world, which the frame hangs from, if it does
    int world_x = 0;
    int world_y = 0;
};

struct LayerFront {
    std::uint16_t map_position = 0;  // the cell, row in the high byte
    int x = 0;  // on the page
    int y = 0;
    const LayerImage* image = nullptr;
};

// Bits ORed into some planes of a page byte: they keep what's behind them, so they're drawn last, as they were.
struct LayerPixels {
    int x = 0;  // the byte's first pixel
    int y = 0;
    std::uint8_t bits = 0;
    std::uint8_t planes = 0;
};

// What's drawn over the view, in the order drawn.
struct LayerOp {
    enum class Kind : std::uint8_t { Sprite, Front, Pixels };
    Kind kind = Kind::Sprite;
    std::size_t index = 0;  // into the list of its kind
};

struct SceneLayers {
    // Which page these are, for one who draws a page more than once and says so: what's found for a page is found once. 0 if unsaid.
    std::uint64_t page = 0;
    // The world pixel at the view's top left, and the black rows a shake leaves above it.
    int view_x = 0;
    int view_y = 0;
    int shake = 0;
    // The picture's own view, for one bigger than the game's: `wide` by `tall` pixels of the world, its top left `pan_x`, `pan_y` from
    // the game's view, which is always inside it (widen).
    int wide = core::IndexedFrame::kWidth;
    int tall = kViewHeight;
    int pan_x = 0;
    int pan_y = 0;
    Tiles tiles;
    // The level's backdrop, fixed to the view: what shows through the tiles at a view pixel is this one at the same place. On every
    // page measured each tile's came from the same place (scene_layers.cpp says how). Null if no tile shows it.
    Backdrop backdrop;
    const FillRecipe* fill = nullptr;  // how the picture goes on past it: null with no backdrop
    std::vector<LayerSprite> sprites;
    std::vector<LayerFront> fronts;
    std::vector<LayerPixels> pixels;
    std::vector<LayerOp> order;
    std::vector<std::uint8_t> status;  // rows kViewHeight to 198 of the page, 320 wide
    // What the bar says, as the page last drew it: an HD face composes the bar's text from this, keeping the sprites the page puts
    // there (the face, the hearts and the bonus letters).
    core::StatusShown status_values;
};

// Adds the bar the scene showed to `out`: its bytes, and the values an HD face composes its words and numbers from.
void add_status(const core::Video& video, const core::ProgramData& data, const core::StatusShown& status, SceneLayers& out);

// Element pictures, made once each: by sprite frame, flip and look, and by front tile. Every level has the same sprites and front tiles.
// And the background's tiles and the backdrop, each read from the video memory once and given again for as long as the bytes it
// was read from are what they were, which is looked at once a page.
class LayerImages {
public:
    LayerImages();
    using TileFrom = std::array<std::uint8_t, 161>;  // a tile's copy in four planes of 32 bytes, its kind, and a mask of 32
    const LayerImage& sprite(const core::Video& video, const core::ProgramData& data, std::uint16_t frame, bool flipped, std::uint8_t look);
    // Whether that sprite has been read: reading one is a few milliseconds on a slow handheld.
    bool has_sprite(std::uint16_t frame, bool flipped, std::uint8_t look) const { return sprites_.find(sprite_key(frame, flipped, look)) != sprites_.end(); }
    const LayerImage& front(const core::Video& video, const core::ProgramData& data, std::uint16_t map_byte);
    // What a tile shows as a background tile, from the tile copies as they are now: the copy itself where it's opaque, and where its
    // kind lets the backdrop through; nowhere if `copied`, as cs:6c0d draws the copy whatever its kind.
    Tile tile(const core::Video& video, const core::ProgramData& data, std::uint8_t tile, bool copied = false);
    Backdrop backdrop(const core::Video& video);
    // The bar as add_status draws it, drawn again only when what it says has changed. The panel and the glyphs it's drawn from are
    // a level's own: another level's bar wants forget_status first.
    void add_status(const core::Video& video, const core::ProgramData& data, const core::StatusShown& status, SceneLayers& out);
    void forget_status() { status_.clear(); }
    // The video memory may have changed: what's kept is looked at again before it's next given.
    void next_page() { ++page_; }
    int last_place = -1;  // the fill place the last picture was in: place_for

private:
    static std::uint32_t sprite_key(std::uint16_t frame, bool flipped, std::uint8_t look) { return static_cast<std::uint32_t>(frame) << 8 | static_cast<std::uint32_t>(flipped ? 4 : 0) | look; }
    struct KeptTile {
        Tile tile;
        TileFrom from{};  // the bytes it was read from
        std::uint64_t looked = 0;        // the page they were last found the same
    };
    std::map<std::uint32_t, LayerImage> sprites_;
    std::map<std::uint16_t, LayerImage> fronts_;
    std::vector<KeptTile> tiles_;  // by tile, then by copied
    Backdrop backdrop_;
    std::vector<std::uint8_t> backdrop_from_;
    std::uint64_t backdrop_looked_ = 0;
    std::vector<std::uint8_t> status_;  // the bar's rows, empty for none kept
    core::StatusShown status_of_;
    std::uint64_t page_ = 1;
    core::Video& scratch(const core::Video& video);
    std::shared_ptr<core::Video> scratch_;  // a copy of LayerImages shares it: it holds nothing between elements
    std::uint64_t scratch_looked_ = 0;      // the page its sprites were last found the video's
};

// Whether a sprite frame has a picture: one the engine holds (draw_sprite draws none past them), and a size in the frame table
// (ds:7190) that isn't nothing.
bool sprite_has_picture(const core::Video& video, const core::ProgramData& data, std::uint16_t frame);

// The layers of the page at `page`, from its scene. False if it has none.
bool scene_layers(const core::Video& video, const core::ProgramData& data, std::uint16_t page, LayerImages& images, SceneLayers& out);

// A background tile read afresh, as LayerImages::tile gives it.
LayerTile tile_of(const core::Video& video, const core::ProgramData& data, std::uint8_t tile, bool copied = false);

// The map, by column and row.
using MapAt = std::function<std::uint8_t(int col, int row)>;

// Whether a drawn tile is one a map byte can show: itself or, if it animates, a frame of it in one of the three phases' tables
// (ds:6688, 6788, 6888; cs:3668 draws them, a page or more apart, so the view's frames aren't all the phase now).
bool shows(const core::ProgramData& data, std::uint8_t map_byte, std::uint8_t tile);

// How many of the page's drawn tiles differ from tile_of the tile, or whose map byte can't show it. -1 if it has no scene.
int tiles_unlike_map(const core::Video& video, const core::ProgramData& data, std::uint16_t page, const MapAt& map);

// A picture `wide` by `tall` pixels of the world around the game's view, from the map, as the camera would show a bigger screen: centred
// on the game's view, and moved along to stay within the columns and rows the camera can show (`columns`, `rows`), the game's view
// still inside it. Past them, if the map's smaller than the picture, is black. Each tile is tile_of its map byte, an animated one in the
// frame the view shows it in (or its own if the view hasn't one). Decorative: the game knows nothing of it, and draws no sprite there.
struct PictureArea {
    int wide = core::IndexedFrame::kWidth;  // the picture's view
    int tall = kViewHeight;
    int columns = 0;  // and the map's the camera can show
    int rows = 0;
    std::uint16_t black = 1;  // the colours that are black, a bit each: black_colours
    std::string backdrop_fill = "recipes";  // the setting: recipe_for
};

// What a level's map most often has over each tile, by count over the whole map, the lower tile on a tie: how a picture goes on past
// the map's top. A rock face's own tiling carries on, and over a cliff's top edge is the sky that's over it everywhere else.
// `above_known` is 0 for a tile the map never has anything over.
struct MapNeighbours {
    bool read = false;
    std::array<std::uint8_t, 256> above{};
    std::array<std::uint8_t, 256> above_known{};
};
MapNeighbours map_neighbours(const MapAt& map, int columns, int rows);

// The colours of a palette (16, 6 bits a channel) that look black, every channel 4 or less: 0 and 6 in every level's.
std::uint16_t black_colours(const std::vector<std::uint8_t>& palette);

// Last, every chunk the picture touches is given all its tiles from the map, and the tiles round it: past the picture, so nothing
// above is placed by them. A chunk at the picture's edge is then the same chunk whichever of its columns the picture has reached,
// and what a scaler reads past the edge is the map.
// `kept` holds the map's neighbours once read, for a caller that widens page after page of one level; without it they're read when needed.
void widen(const core::Video& video, const core::ProgramData& data, const MapAt& map, const PictureArea& area, SceneLayers& out, LayerImages& images, MapNeighbours* kept = nullptr);

// For Enhanced to make a picture's chunks before the camera shows them: the map's tiles `chunks` chunks further all round than the
// picture's own chunks reach, each as widen gives it, an animated one in the frame the view shows it in. None past the map's edges,
// whose tiles widen makes from the picture's: a chunk with any there is left to be made when it's shown.
void reach_ahead(const core::Video& video, const core::ProgramData& data, const MapAt& map, const PictureArea& area, int chunks, SceneLayers& out, LayerImages& images);

// The whole tiles a picture shows past the spawn trigger around the game's view (cs:8022): what Enhanced's widescreen adds to it when
// the player asks for enemies to spawn there. Counted from the layers as `widen` placed them, so a map smaller than the picture has its
// spare where it was put. All zero when the picture shows no more than the game's own view.
core::SpawnView view_surplus(const SceneLayers& layers);

// The layers drawn at 320, as the page was.
core::IndexedFrame compose(const SceneLayers& layers);

// Where the layers composed first differ from the real page, as a pixel, or -1 if nowhere. -2 if it has no scene.
int layers_differ(const core::Video& real, const core::ProgramData& data, std::uint16_t page, LayerImages& images);

}  // namespace systems
