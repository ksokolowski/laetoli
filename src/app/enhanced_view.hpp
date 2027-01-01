// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <deque>
#include <utility>
#include <vector>

#include "app/session.hpp"
#include "app/play_loop.hpp"
#include "presentation/layered.hpp"
#include "presentation/close_in.hpp"
#include "presentation/pan_strip.hpp"
#include "presentation/side_fill.hpp"
#include "presentation/menu/menu_draw.hpp"
#include "presentation/presenter.hpp"
#include "presentation/ticker.hpp"
#include "systems/scene_layers.hpp"

namespace app {

// What Enhanced draws a level's page from, kept from page to page.
struct EnhancedLevel {
    systems::LayerImages images;
    systems::MapNeighbours neighbours;  // of the level below, read when a picture first reaches past its map
    std::pair<int, int> neighbours_of{-1, -1};  // the level, and the one last gone on to
    // The level's picture, and a second kept in the colours a colour move is going to, so that neither is upscaled again a step.
    std::array<presentation::LayeredPicture, 2> pictures;
    int lit = 0;  // which is in the colours on show, or those a move set out from
    presentation::LayeredPicture& picture() { return pictures[static_cast<std::size_t>(lit)]; }
    const presentation::LayeredPicture& picture() const { return pictures[static_cast<std::size_t>(lit)]; }
    presentation::Picture walked;  // between the two, while the colours move
    bool other_ready = false;      // the second has everything this view shows
    std::uint64_t readied_page = 0;  // the page it was last given parts for: a few a page
    bool walking = false;          // the picture last made was that one
    bool whole_always = false;     // a check's: every picture drawn whole
    bool whole_next = false;       // or the one before it was: the next rows asked for are all of it
    // The rows of the picture last made that differ from the one before.
    presentation::PictureRows take_changed();
    // One budget for both pictures: each may hold what the other leaves of kept_budget().
    void share_budget();
    std::size_t peak_bytes = 0;  // of both at once
    // Both pictures' parts and bytes, as one.
    presentation::LayeredPicture::Kept kept() const;
    // The pictures below, of pages that aren't the level's and the moments between: made again if they're wanted.
    void forget_between();
    presentation::StyledCache whole;  // any other page
    presentation::PanStrip map;       // the map between levels, its whole image upscaled once
    presentation::Picture whole_wide;  // a level's end, after the close-in, in the middle of a wider picture
    presentation::PanStrip rise;       // game over's picture with the black it rises from, upscaled once
    presentation::Picture risen;
    presentation::Picture whole_dressed;  // and a level's, with the bar or the summary's words in the run's face
    presentation::SideFill sides;         // a screen that isn't a level's, as big as the area
    presentation::StyledCache walk_back;  // the walk's picture behind its sprites, upscaled once
    presentation::SideFill walk_sides;    // and as big as the area
    presentation::Picture walk_page;      // with the sprites over it
    presentation::Picture wiped;          // a close's or an open's step, as big as the level's picture
};
// The page as Enhanced shows it: a level's from its layers, part by part; any other page upscaled whole.
// How much of the world a picture shows, in the game's pixels with the status bar: 320 by 200, or more for widescreen.
using Area = std::pair<int, int>;
inline constexpr Area kGameArea{320, 200};
// The part of an `area` that shows the world: the status bar takes the bottom rows, and the map's reach is the level's.
systems::PictureArea world_area(const Session& game, Area area, const std::string& backdrop_fill);
// In an `area` bigger than the game's, a level's page shows the map around its view. `text` draws the bar's values again as a run
// does.
const presentation::Picture& enhanced_page(const Session& game, const presentation::PictureStyle& style, EnhancedLevel& level, Area area = kGameArea, const PlayText& text = PlayText{});

// The layers of a level's `page`, as wide as the area, if the scene still has it.
bool level_layers(const Session& game, Area area, const std::string& backdrop_fill, EnhancedLevel& level, systems::SceneLayers& out, std::uint16_t page);

// The bar's values drawn again in a vector face, at the picture's scale, when the run has one: nothing otherwise, so the bar stays
// the page's own.
presentation::StatusHud status_hud_of(const PlayText& text);

// Enhanced in the window: as enhanced_page, and with smooth motion between a level's pages if the style has it.
class EnhancedView {
public:
    // The page just made, or the same one again. A level's page that follows on from the last starts where that one was. `text` is
    // what the bar's values draw in, if anything, for this page and the moves towards the one after.
    const presentation::Picture& take(const Session& game, const presentation::PictureStyle& style, Area area = kGameArea, const PlayText& text = PlayText{});
    bool moving() const { return moving_; }
    // The layers of the page just taken, as the picture placed them.
    const systems::SceneLayers& drawn() const { return drawn_; }
    // t of the way from the last page to the one taken.
    const presentation::Picture& towards(double t);
    // A level's chunks round its picture made before the camera shows them, one at a time on all the cores, then the sprite frames
    // its sprites are likeliest to show next, as many as will be done in `seconds`: called after a present, with the time to spare
    // before the next picture's begun (enhanced_ahead.cpp). LAETOLI_AHEAD=0 turns it off.
    void make_ahead(double seconds);
    void arrived() { moving_ = false; }
    // How far the picture last taken was drawn towards its page, 0 to 1.
    double first_shown() const { return first_; }
    // The next page taken is shown `t` of the way to the one after, as it's shown that late: a slide or a level's moves start there,
    // not at 0. If it isn't shown at all, `held`, a slide's picture isn't drawn: the page after draws where it is by then.
    void shown_late(double t, bool held) {
        late_next_ = t;
        held_next_ = held;
    }
    presentation::LayeredPicture::Kept kept() const { return level_.kept(); }
    // Whether the picture last taken is a level's, made from its layers: only that one's changed rows are known.
    bool layered() const { return layered_; }
    // The picture last taken, if it was a close's or an open's step, at that step.
    const presentation::Picture* wipe_shown() { return wiping_ ? &wipe_at(slide_to_.first) : nullptr; }
    // The world pixel at the top left of the game's view in the picture last made, as a move has it.
    std::pair<int, int> shown_view() const { return shown_view_; }
    // What draws what's over the page again where a level's picture has its view, or nothing: as PlayHooks::follow gives it.
    void follow(OverAt over_at) { over_at_ = std::move(over_at); }
    const OverAt& over_at() const { return over_at_; }
    // The rows of a level's picture drawn since this was last asked.
    presentation::PictureRows take_changed() { return level_.take_changed(); }
    // A still page's: whether `shown` is its picture or that with its sides, its changed parts to be sent alone (not with
    // draw_whole_always), and the parts of `shown` changed since last asked.
    bool shows_still(const presentation::Picture& shown) const { return !level_.whole_always && (&shown == &level_.whole.last() || &shown == &level_.sides.last()); }
    presentation::PictureChange take_still_changed(const presentation::Picture& shown) {
        const presentation::PictureRows rows = level_.whole.take_changed();
        const presentation::PictureChange sides = level_.sides.take_changed();
        return &shown == &level_.sides.last() ? sides : presentation::PictureChange{rows};
    }
    void draw_whole_always(bool on) {
        level_.whole_always = on;
        for (presentation::LayeredPicture& picture : level_.pictures) picture.draw_whole_always(on);
    }

private:
    void begin_take();
    const presentation::Picture& towards_first();
    // A screen that pans as a whole, the map or the choice screen's pattern: it's shown between its steps at the display's rate.
    enum class Slide { None, Map, Motif, Close, Rise, Walk, Wipe };
    void settle(bool layered);
    const presentation::Picture& take_map(const systems::MapScreen& map, const Session& game, const presentation::PictureStyle& style, Area area);
    const presentation::Picture& take_motif(const systems::MotifScreen& motif, const Session& game, const presentation::PictureStyle& style, Area area);
    const presentation::Picture& slide_to(Slide slide, std::pair<double, double> place, int width);
    const presentation::Picture& take_rise(const systems::GameOverScreen& over, const Session& game, const presentation::PictureStyle& style, Area area);
    const presentation::Picture& rise_at(double rise);
    const presentation::Picture& take_walk(const systems::TitleSequence& title, const Session& game, const presentation::PictureStyle& style, Area area);
    const presentation::Picture& walk_at(double t);
    const presentation::Picture& take_close(const systems::LevelEnd::Circle& circle, const Session& game, const presentation::PictureStyle& style);
    // A close or an open as big as the level's picture, so the window's size doesn't change for it. Nothing if there's no picture to
    // make it from.
    const presentation::Picture& take_wipe(const core::Scene::Wipe& wipe, const Session& game, const presentation::PictureStyle& style, Area area);
    // Its picture at `step`, which may be between two of the game's.
    const presentation::Picture& wipe_at(double step);

    EnhancedLevel level_;
    std::deque<systems::SceneLayers> shown_;  // the pages taken, the last first, their tiles kept for the edges of a view between pages
    presentation::SpriteMoves moves_;
    systems::SceneLayers drawn_;  // the last, with the tiles of those before it, which a view between pages may show
    bool moving_ = false;
    std::uint64_t pages_taken_ = 0;
    double late_next_ = 0.0;
    double late_ = 0.0;  // the page being taken's, as late_next_ was
    double first_ = 0.0;  // how far its picture was drawn
    bool layered_ = false;
    int level_pages_ = 0;  // a level's pictures taken one after another, to forget the others once it's settled
    bool wipe_kept_ = false;  // wipe_base_ is this close's
    bool wiping_ = false;     // the picture last taken is a close's or an open's
    bool held_next_ = false;
    bool held_ = false;  // the page being taken's, as held_next_ was
    std::pair<int, int> shown_view_{};
    OverAt over_at_;
    Slide slide_ = Slide::None;  // what the picture last taken is, if it slides
    std::pair<double, double> slide_from_{};
    std::pair<double, double> slide_to_{};
    int slide_width_ = 0;
    const systems::MotifScreen* motif_ = nullptr;
    int slide_height_ = core::IndexedFrame::kHeight;  // the choice screen's, as tall as the area
    int wipe_rows_ = 0;    // wipe_base_'s rows of the world
    int wipe_middle_ = 0;  // and the row or column of the game's view's middle the black closes on or opens from
    presentation::Picture frozen_;  // the level's last picture, which the close-in closes on
    presentation::Picture closed_;
    presentation::Picture unshown_;  // a held slide's picture
    std::pair<double, double> close_centre_{};  // the circle's centre in that picture's game pixels
    std::uint32_t outside_ = 0;
    std::uint32_t wipe_black_ = 0;     // the colour a close closes to, and an open opens from
    presentation::Picture wipe_base_;  // the level's last picture, which a close closes on, or the view an open opens on
    struct KeptSprite {
        const systems::LayerImage* image = nullptr;
        int left = 0;
        int top = 0;
        std::uint16_t slot = 0xffff;  // its record, to match it with the page before
    };
    std::vector<KeptSprite> rise_sprites_;  // game over's, on the page last taken
    std::vector<KeptSprite> walk_sprites_;  // the walk's, on the page last taken
    std::vector<KeptSprite> walk_from_;     // and the page before
    const presentation::Picture* walk_filled_ = nullptr;  // the walk's picture, as big as the area, with no sprites
    std::vector<std::uint8_t> walk_colours_;              // its sprites' colours
    presentation::Picture rise_bar_;        // and its bar, as the page has it
    std::pair<int, int> level_at_{-1, -1};  // the level, and the one last gone on to
    core::IndexedFrame page_;
    std::vector<std::uint8_t> palette_;
    std::optional<Session::ColourMove> colour_move_;
    // make_ahead's: the tiles a ring of chunks past the picture, made again when its view's in another chunk or it's another level;
    // and the page's sprites' likeliest next frames.
    struct SpriteKey {
        std::uint16_t frame = 0;
        bool flipped = false;
        std::uint8_t look = 0;
        bool operator==(const SpriteKey& o) const { return frame == o.frame && flipped == o.flipped && look == o.look; }
    };
    struct Ahead {
        const Session* game = nullptr;  // the last page taken's
        Area area{};
        systems::SceneLayers layers;  // drawn_, and the map's tiles past it
        std::pair<int, int> chunk{0, 0};  // the chunk of the world the picture's top left was in
        std::pair<int, int> level_at{-1, -1};
        std::pair<int, int> view{0, 0};  // the picture's top left in the world, at the last call
        std::pair<int, int> toward{0, 0};  // which way it last moved, each -1, 0 or 1
        std::uint64_t page = 0;  // pages_taken_ the chunks and sprites are for
        bool chunks_done = false;  // none left to make
        bool made_all = false;     // and no sprite either
        std::vector<SpriteKey> sprites;  // the page's sprites' next frames, likeliest first
        std::size_t next_sprite = 0;
        double chunk_time = 0.003;  // what a chunk takes, in seconds: up at once with a slower one, down slowly, and as it waits
        double sprite_time = 0.003;  // and a sprite
        void from(const Session& taken, Area taken_in) {
            game = &taken;
            area = taken_in;
        }
    };
    Ahead ahead_;
    void queue_sprites_ahead();
    bool make_chunks_ahead(double until);   // false if the time ran out first
    bool make_sprites_ahead(double until);
    presentation::PictureStyle style_;
    PlayText text_{};  // what the status bar's values draw in, as the last page taken took
};

// The page in the window, in the window's style.
void show_game_page(presentation::Presenter& presenter, const Session& game, EnhancedView& view, const presentation::MenuCanvas* over, const PlayText& text = PlayText{});

// The wait for the page's time to be up, with pictures on the way to it at the display's rate if it's moving. `page_work` is how long
// a page's picture takes from when it's due to its present, for the refresh it can make.
void wait_moving(presentation::Presenter& presenter, EnhancedView& view, presentation::Ticker& ticker, double seconds, const presentation::MenuCanvas* over,
                 double page_work);

}  // namespace app
