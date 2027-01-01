// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <algorithm>
#include <array>
#include <cstdint>
#include <map>
#include <vector>

#include "presentation/hd_text.hpp"
#include "presentation/kept_budget.hpp"
#include "presentation/layered_chunks.hpp"
#include "presentation/layered_draw.hpp"
#include "presentation/motion.hpp"
#include "presentation/picture.hpp"
#include "systems/scene_layers.hpp"

namespace presentation {

// The bar's text drawn again in a vector face: the run's body face at the picture's scale. Nothing when a run hasn't one, so
// Classic, a missing face and a scale-one picture stay the page's own status bar.
struct StatusHud {
    const HdText* face = nullptr;
    int scale = 1;
    bool ready() const { return face != nullptr && face->ok() && scale > 1; }
};

// Enhanced from a level's layers rather than its page: each part upscaled once and kept, then put together at the scale. The background
// goes in chunks of tiles, each with its neighbours' edges so no seams show, over the backdrop, fixed to the view; sprites and front tiles as pictures with transparency;
// the pixels ORed in take their colour from the page, as they did; the status bar as a strip, its values in vector text where the run
// has a face for them. With nearest scaling it's the page's upscale, byte for byte.
class LayeredPicture {
public:
    // The picture, kept until the next.
    const Picture& compose(const systems::SceneLayers& layers, const core::IndexedFrame& page, const std::vector<std::uint8_t>& palette, const PictureStyle& style);
    // With each part where `at` puts it: between this page and the last one, for smooth motion.
    const Picture& compose(const systems::SceneLayers& layers, const core::IndexedFrame& page, const std::vector<std::uint8_t>& palette, const PictureStyle& style, const Placement& at);
    // And the bar's values in vector text where the run has a face for them.
    const Picture& compose(const systems::SceneLayers& layers, const core::IndexedFrame& page, const std::vector<std::uint8_t>& palette, const PictureStyle& style, const Placement& at, const StatusHud& hud);

    // Whether what's kept is in these colours.
    bool shows(const std::vector<std::uint8_t>& palette) const { return palette == palette_; }
    // What a picture of these layers would upscale, made and kept without the picture, at most `most` parts a call: for a picture
    // in colours not on show yet, readied a little a page. True once nothing's left to make.
    bool prepare(const systems::SceneLayers& layers, const core::IndexedFrame& page, const std::vector<std::uint8_t>& palette, const PictureStyle& style, const Placement& at, const StatusHud& hud,
                 int most);

    // Chunks round the last picture's, made before the camera shows them, in the kept colours and style: from `tiles`
    // (systems::reach_ahead's), the ring `ring` chunks out, nearest first and the side `toward` (the camera's last move, each -1, 0
    // or 1) before the others, at most `most` a call, on as many cores. One whose tiles `tiles` hasn't all of is left, as is one kept
    // already. How many it made: 0 once there's none left to make.
    int prepare_ahead(const systems::Tiles& tiles, int ring, std::pair<int, int> toward, int most);

    // A sprite's picture made before a picture shows it, in the kept colours and style. False if it's made already, or there are none
    // kept yet.
    bool prepare_sprite_ahead(const systems::LayerImage& image);

    // A sprite or front tile upscaled, kept with the rest: its own size times the scale.
    const Picture& element(const systems::LayerImage& image, const std::vector<std::uint8_t>& palette, const PictureStyle& style);
    // A sprite's: an effect's word or score in the face where the run has one (banner_text), else its element.
    const Picture& sprite_element(const systems::LayerSprite& sprite, const std::vector<std::uint8_t>& palette, const PictureStyle& style, const StatusHud& hud);
    // That word or score made ahead of the first picture that shows it, in the colours and style kept now. False if it's made already,
    // or these aren't the kept colours and style.
    bool warm_banner(const systems::LayerImage& image, std::uint16_t frame, const std::vector<std::uint8_t>& palette, const PictureStyle& style, const StatusHud& hud);
    // What it keeps: how many upscaled parts, the background's chunks, the sprites and the banners, and the bytes of all it holds,
    // the canvas, the bar and the backdrop too, now and at most.
    struct Kept {
        std::size_t parts = 0;
        std::size_t bytes = 0;
        std::size_t peak_bytes = 0;
        std::array<std::size_t, 4> made{};  // parts upscaled so far: chunks, elements, bars, backdrops
        std::size_t made_ahead = 0;  // chunks made by prepare_ahead
        std::size_t shown_ahead = 0;  // and of them, placed in a picture since
        std::size_t sprites_made_ahead = 0;  // by prepare_sprite_ahead
        std::size_t sprites_shown_ahead = 0;
    };
    Kept kept() const;
    // The most it may hold: past it, parts go until a quarter of it is free. A share of kept_budget() unless set.
    void keep_within(std::size_t most) { most_kept_bytes_ = most; }

    // The canvas's rows drawn since this was last asked, and none from then on: what a display that has the picture as it was then
    // needs again.
    PictureRows take_changed() {
        const PictureRows rows = changed_;
        changed_ = {};
        return rows;
    }
    // Every picture drawn whole, as if it were the first: what the changed-only drawing is checked against.
    void draw_whole_always(bool on) { whole_always_ = on; }

    // A sprite's picture for a page drawn without layers, made again when the colours or the style change.
    const Picture& element_in(const systems::LayerImage& image, const std::vector<std::uint8_t>& palette, const PictureStyle& style) {
        if (palette != palette_ || !(style == style_)) forget_if_changed(palette, style);
        return element(image, palette, style);
    }

    // The status bar by itself, as compose makes it, for a page that has no layers to compose.
    const Picture& bar(const core::IndexedFrame& page, const systems::SceneLayers& layers, const StatusHud& hud, const std::vector<std::uint8_t>& palette, const PictureStyle& style) {
        forget_if_changed(palette, style);  // game over's fade
        found_.status = false;
        return status(page, layers, hud, palette, style);
    }

private:
    using ChunkKey = std::uint64_t;  // what's in it with its edges: its pixels don't depend on where it is, so equal chunks share one
    using Run = LayeredPictureRun;
    using Chunk = LayeredChunk;
    struct Element {
        Picture picture;
        std::uint64_t used = 0;
        bool ahead = false;  // made before a picture showed it, and none has yet
    };
    // Where the game's view is in the picture being made, and the rows the view takes: below a shake's, above the status bar's.
    struct Frame {
        int scale = 1;
        int left = 0;
        int above = 0;
        int top = 0;
        int bottom = 0;
        bool operator==(const Frame& o) const { return scale == o.scale && left == o.left && above == o.above && top == o.top && bottom == o.bottom; }
    };
    using Wanted = std::pair<ChunkKey, NearTiles>;
    struct AheadChunk {
        int order = 0;  // nearest first, and the way the camera's going before the others
        Wanted wanted;
    };
    // The chunk at (cx, cy), outside the picture's `in`, into `found` if it's to be made ahead (prepare_ahead).
    void consider_ahead(int cx, int cy, const std::array<int, 4>& in, std::pair<int, int> toward, std::vector<AheadChunk>& found);
    void make_chunks(const std::vector<Wanted>& wanted, const std::vector<std::uint8_t>& palette, const PictureStyle& style);
    const Chunk& placed_chunk(ChunkKey key);
    std::vector<Wanted> find_chunks(const systems::SceneLayers& layers, const std::array<int, 4>& range);
    const Picture& backdrop(const systems::Backdrop& from, const systems::FillRecipe& fill, int beside, int over, const std::vector<std::uint8_t>& palette, const PictureStyle& style);
    const Picture& status(const core::IndexedFrame& page, const systems::SceneLayers& layers, const StatusHud& hud, const std::vector<std::uint8_t>& palette, const PictureStyle& style);
    const Picture& banner_element(const systems::LayerImage& image, std::uint16_t frame, const std::vector<std::uint8_t>& palette, const PictureStyle& style, const StatusHud& hud);
    void forget_if_changed(const std::vector<std::uint8_t>& palette, const PictureStyle& style);
    void forget_oldest();
    void count_kept(std::size_t bytes);
    // All it holds, in bytes; and a part's, with its runs and its place in the map.
    std::size_t held() const;
    static std::size_t chunk_bytes(const Chunk& chunk);
    static std::size_t element_bytes(const Element& element);

    std::map<ChunkKey, Chunk> chunks_;
    LayeredPictureTiles tiles_;  // the picture being made's
    LayeredPictureTiles ahead_tiles_;  // prepare_ahead's
    std::size_t made_ahead_ = 0;
    std::size_t shown_ahead_ = 0;
    std::size_t sprites_made_ahead_ = 0;
    std::size_t sprites_shown_ahead_ = 0;
    ChunkKeys keys_;
    struct PlacedChunk {
        const Chunk* chunk = nullptr;
        int x = 0;  // its top left on the canvas
        int y = 0;
    };
    struct PlacedBackdrop {
        const Picture* picture = nullptr;
        int x = 0;  // its top left on the canvas
        int y = 0;
    };
    // An element where the picture has it, or a byte of ORed pixels: its square on the canvas.
    struct PlacedPart {
        const Picture* picture = nullptr;  // null for pixels
        std::size_t pixels = 0;            // which of the layers' pixels, for the picture being made
        int x = 0;
        int y = 0;
        int width = 0;
        int height = 0;
        std::uint64_t key = 0;  // what pixels show
        bool operator==(const PlacedPart& o) const { return picture == o.picture && x == o.x && y == o.y && width == o.width && height == o.height && key == o.key; }
    };
    // What a picture is made of and where: the picture being made's, and the one the canvas holds.
    struct Layout {
        bool whole = false;  // the canvas holds all of it, its parts still kept
        int width = 0;
        int height = 0;
        Frame frame;
        PlacedBackdrop back;
        std::uint64_t backdrops_made = 0;
        int chunk_columns = 0;
        std::vector<PlacedChunk> chunks;  // row by row
        std::vector<PlacedPart> parts;    // in the order drawn
        std::uint64_t status = 0;
        // The same canvas, view and backdrop, and the chunks' squares in the same places: what's in them may differ.
        bool laid_as(const Layout& o) const {
            return width == o.width && height == o.height && frame == o.frame && back.picture == o.back.picture && back.x == o.back.x && back.y == o.back.y &&
                   backdrops_made == o.backdrops_made && chunk_columns == o.chunk_columns && chunks.size() == o.chunks.size() && !chunks.empty() &&
                   chunks.front().x == o.chunks.front().x && chunks.front().y == o.chunks.front().y;
        }
    };
    // What the parts are drawn from.
    struct Source {
        const systems::SceneLayers& layers;
        const core::IndexedFrame& page;
        const std::vector<std::uint8_t>& palette;
        int scale;
    };
    struct Reach {
        int left = 0, right = 0, top = 0, bottom = 0;
    };
    void place_background(const systems::SceneLayers& layers, const Placement& at, const Frame& f, const std::vector<std::uint8_t>& palette, const PictureStyle& style);
    void place_parts(const systems::SceneLayers& layers, const core::IndexedFrame& page, const Placement& at, const Frame& f, const std::vector<std::uint8_t>& palette, const PictureStyle& style,
                     const StatusHud& hud);
    void draw_chunk(const PlacedChunk& p, int side, int top, int bottom);
    void draw_part(const PlacedPart& part, const Source& from, const Clip& clip);
    void draw_whole(const Source& from, const Frame& f);
    void draw_changed(const Source& from, const Frame& f);
    void draw_bar(const Picture& bar, int left, int top);
    void mark_changed(int side);
    Reach reach_of(const PlacedPart& part, int side) const;
    static bool over_backdrop(Picture& canvas, const PlacedChunk& p, int top, int bottom, const PlacedBackdrop& back);
    // What was found for the page last drawn, good for its other pictures: a page told apart by SceneLayers::page.
    struct Found {
        std::uint64_t page = 0;
        std::uint64_t generation = 0;
        std::array<int, 4> chunks{};  // the chunks' first column and row, and one past the last
        std::vector<ChunkKey> keys;   // theirs, row by row
        bool status = false;          // the bar's picture is this page's
        bool backdrop = false;        // and the backdrop's
    };
    // Whether `layers` are the page things were last found for; if not, they are from now on, with nothing found.
    bool same_page(const systems::SceneLayers& layers);
    Found found_;
    Layout now_;    // the picture being made
    Layout drawn_;  // the one the canvas holds
    std::vector<std::uint8_t> changed_chunks_;  // of now_'s, 1 where the canvas hasn't it
    PictureRows changed_;  // since last taken
    bool whole_always_ = false;
    std::map<const systems::LayerImage*, Element> elements_;
    std::map<const systems::LayerImage*, Element> banners_;  // an empty picture for a frame that isn't one
    std::pair<const HdText*, int> status_glyphs_{nullptr, 0};  // the face and scale the bar's glyphs were readied in
    std::size_t kept_bytes_ = 0;  // of chunks_, elements_ and banners_
    std::size_t most_kept_bytes_ = kept_budget();
    std::uint64_t turn_ = 1;  // one a picture
    std::uint64_t generation_ = 1;  // of the palette and style
    std::size_t peak_kept_bytes_ = 0;
    std::array<std::size_t, 4> made_{};  // chunks, elements, bars, backdrops
    std::uint64_t status_key_ = 0;  // 0 for none kept
    Picture status_;
    systems::Backdrop backdrop_from_;
    int backdrop_beside_ = 0;
    int backdrop_over_ = 0;
    const systems::FillRecipe* backdrop_fill_ = nullptr;
    Picture backdrop_;
    std::uint64_t backdrops_made_ = 0;
    bool backdrop_solid_ = false;  // every pixel of it opaque
    Picture canvas_;
    std::vector<std::uint8_t> palette_;
    PictureStyle style_;
};

}  // namespace presentation
