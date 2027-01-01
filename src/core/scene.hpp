// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <array>
#include <cstdint>
#include <vector>

namespace core {

// What a level's page shows, kept as the game draws it: what Enhanced draws from, at any size or between frames.
// It holds the drawing's inputs, not its pixels, and drawn back with the same routines it gives the page byte for byte (systems/scene_draw).

// A cell of the circular back copy at ds:3f40, twelve rows of twenty, as last drawn into.
struct SceneCell {
    // pad_ members fill what would be padding, kept at zero: the save writes this struct as its bytes (save_file.cpp).
    bool drawn = false;
    bool copied = false;  // cs:6c0d's: the tile's copy as it is, whatever its kind
    std::uint8_t tile = 0;
    std::uint8_t pad_before_redraw_from{};
    std::uint16_t redraw_from = 0;  // where a masked tile's backdrop came from
    std::uint8_t fine_y = 0;
    std::uint8_t pad_end{};
};

// One thing drawn over the view, in the order drawn.
struct SceneOp {
    enum class Kind : std::uint8_t { Sprite, Front, Pixels };
    Kind kind = Kind::Sprite;
    // A sprite: its frame without flags, and where. slot is its record, so frames can be matched up; 0xffff if none.
    std::uint16_t frame = 0;
    bool flipped = false;
    std::uint8_t look = 0;
    std::int16_t left = 0;
    std::int16_t bottom = 0;
    std::uint16_t slot = 0xffff;
    // Where its record is in the world, which the frame hangs from by its hot spot (cs:2779). Not for a frame placed on the screen.
    bool in_world = false;
    std::int16_t world_x = 0;
    std::int16_t world_y = 0;
    // A sprite wholly past the view that a wider picture shows: the game didn't draw it, and the page never has it.
    bool margin = false;
    // A front tile: its map place, its byte, and the camera as it was.
    std::uint16_t map_position = 0;
    std::uint16_t map_byte = 0;
    std::uint16_t camera_col = 0;
    std::uint16_t camera_row = 0;
    std::uint8_t fine_y = 0;
    // Pixels: bits ORed into some planes at a VGA offset: sparkles, wind, chain links.
    std::uint16_t at = 0;
    std::uint8_t bits = 0;
    std::uint8_t planes = 0;
};

// The view's own place, from cs:3a27, which begins a page.
struct SceneView {
    std::uint16_t scroll_base = 0;
    std::uint8_t fine_y = 0;
    std::uint16_t wrap_col = 0;
    std::uint16_t wrap_row = 0;
    std::uint16_t shake = 0;
    std::uint16_t camera_col = 0;
    std::uint16_t camera_row = 0;
};

inline constexpr int kSceneCells = 12 * 20;
using SceneCells = std::array<SceneCell, kSceneCells>;

// A page's scene: the cells as they were when the view was copied from them, which later tiles don't change, and what went over.
struct PageScene {
    std::uint16_t page = 0;
    bool begun = false;
    SceneView view;
    SceneCells cells{};
    std::vector<SceneOp> ops;
};

// The status bar's numbers as last drawn, which both pages share. -1 is not drawn since the panel.
struct StatusShown {
    int lives = -1;
    std::int64_t score = -1;
    int energy = -1;
    int letters = -1;
    std::array<std::uint8_t, 7> score_glyphs{};  // the digits the score's cells show, as the bar draws them: six from the score, then a 0
};

// The summary's letters and digits as the page last drawn has them: where each cell's first byte is, and what it says.
struct TallyCell {
    std::uint16_t at = 0;
    char says = ' ';
};
struct TallyShown {
    bool drawn = false;
    std::uint16_t page = 0;
    std::vector<TallyCell> cells;
};

struct Scene {
    static constexpr int kCellRows = 12;
    static constexpr int kCellCols = 20;
    static constexpr std::uint16_t kBackCopy = 0x3f40;
    static constexpr std::uint16_t kCellRowBytes = 0x280;
    static constexpr std::uint16_t kPageBytes = 8000;

    SceneCells cells{};  // as they are now
    std::array<PageScene, 2> pages{};
    std::size_t drawing = 0;  // the page being drawn
    StatusShown status;
    TallyShown tally;  // none once a level's page begins
    // The sprites a page with no scene last drew, and those it didn't, wholly past the view, with their places: the summary's and
    // game over's, which Enhanced draws again over its own picture, in the margins too. Kept only while asked, none once a level's
    // page begins.
    bool keeping_sprites = false;
    std::uint16_t sprites_page = 0;
    std::vector<SceneOp> kept_sprites;
    int stray_cells = 0;  // tile draws not on a cell's corner: the check says so
    // The black transition on the page showing, for a picture drawn other than from the page: cs:30c6's close or cs:3054's open, and
    // its step, 10 once the open is whole. None once a page is flipped to.
    struct Wipe {
        enum class Kind : std::uint8_t { None, Close, Open };
        Kind kind = Kind::None;
        int step = 0;
    };
    Wipe wipe;

    // The cell a back copy offset begins, or -1.
    static int cell_at(std::uint16_t at) {
        const int from = at - kBackCopy;
        if (from < 0 || from >= kCellRows * kCellRowBytes || (from % kCellRowBytes) % 2 != 0 || (from % kCellRowBytes) >= kCellCols * 2) return -1;
        return (from / kCellRowBytes) * kCellCols + (from % kCellRowBytes) / 2;
    }
    void tile_drawn(std::uint16_t at, SceneCell cell) {
        const int index = cell_at(at);
        if (index < 0) {
            ++stray_cells;
            return;
        }
        cell.drawn = true;
        cells[static_cast<std::size_t>(index)] = cell;
    }
    void begin_page(std::uint16_t page, const SceneView& view) {
        std::size_t at = 1 - drawing;  // the two pages take turns
        for (std::size_t i = 0; i < pages.size(); ++i) {
            if (pages[i].begun && pages[i].page == page) at = i;
        }
        drawing = at;
        tally = {};
        kept_sprites.clear();
        pages[at] = PageScene{page, true, view, cells, {}};
    }
    void add(const SceneOp& op) {
        if (pages[drawing].begun) pages[drawing].ops.push_back(op);
        if (keeping_sprites && op.kind == SceneOp::Kind::Sprite) kept_sprites.push_back(op);
    }
    // Something drawn at a VGA offset that a scene doesn't hold: a page it's on isn't described from then.
    void drawn_over(std::uint16_t at) {
        for (PageScene& p : pages) {
            if (p.begun && static_cast<std::uint16_t>(at - p.page) < kPageBytes) p.begun = false;
        }
    }
    const PageScene* of_page(std::uint16_t page) const {
        for (const PageScene& p : pages) {
            if (p.begun && p.page == page) return &p;
        }
        return nullptr;
    }
};

}  // namespace core
