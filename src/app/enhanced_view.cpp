// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "app/enhanced_view.hpp"

#include <algorithm>
#include <utility>
#include <cmath>
#include <cstring>

#include "app/enhanced_pages.hpp"
#include "systems/camera.hpp"

#include "presentation/banner_text.hpp"
#include "presentation/colour_walk.hpp"
#include "presentation/enhance/parallel_rows.hpp"
#include "presentation/frame_counters.hpp"
#include "presentation/layered_draw.hpp"
#include "systems/end_screens.hpp"
#include "systems/level_end.hpp"
#include "systems/motif_screen.hpp"
#include "presentation/motion.hpp"

namespace app {
namespace {

// The same page again, as a menu over it shows it: everything where it was.
bool same_places(const systems::SceneLayers& a, const systems::SceneLayers& b) {
    if (a.view_x != b.view_x || a.view_y != b.view_y || a.sprites.size() != b.sprites.size()) return false;
    for (std::size_t i = 0; i < a.sprites.size(); ++i) {
        if (a.sprites[i].left != b.sprites[i].left || a.sprites[i].top != b.sprites[i].top || a.sprites[i].slot != b.sprites[i].slot) return false;
    }
    return true;
}

// What a level's picture is made in: the colours on show, and the move they're part of, if it's one that gives them.
struct Colours {
    const std::vector<std::uint8_t>& now;
    const std::optional<Session::ColourMove>& move;
    bool at_once;  // a picture by itself: the second made whole for it, not a few parts a page
};

// The move, if its steps from where it set out are the colours on show.
std::optional<Session::ColourMove> move_showing(std::optional<Session::ColourMove> move, const std::vector<std::uint8_t>& now) {
    if (!move || move->from.size() != now.size() || move->to.size() != now.size()) return std::nullopt;
    for (std::size_t i = 0; i < now.size(); ++i) {
        if (presentation::walked(move->from[i], move->to[i], move->step) != now[i]) return std::nullopt;
    }
    return move;
}

// A level's picture. While its colours move, the picture in the colours they set out from and the one in those they're going to,
// each kept as any is, and every byte as far between them as the colours have gone: nothing is upscaled again for a step. The second
// picture's parts are made a few a page, as many as there are cores, unless it's a picture by itself; until it has them all, the pixels walk towards
// their nearest colours' ends.
const presentation::Picture& level_picture(EnhancedLevel& level, const systems::SceneLayers& layers, const core::IndexedFrame& page, const Colours& colours,
                                           const presentation::PictureStyle& style, const presentation::Placement& at, const presentation::StatusHud& hud) {
    constexpr int kDacScale = 4;  // 6 bits a colour to 8
    level.share_budget();
    presentation::LayeredPicture* other = &level.pictures[static_cast<std::size_t>(1 - level.lit)];
    if (!colours.move) {
        if (level.walking) {
            if (other->shows(colours.now)) level.lit = 1 - level.lit;
            other = &level.pictures[static_cast<std::size_t>(1 - level.lit)];
            *other = presentation::LayeredPicture{};
            other->draw_whole_always(level.whole_always);
            level.walking = false;
            level.other_ready = false;
            level.whole_next = true;
        }
        return level.picture().compose(layers, page, colours.now, style, at, hud);
    }
    if (!level.picture().shows(colours.move->from) && other->shows(colours.move->from)) {
        level.lit = 1 - level.lit;
        other = &level.pictures[static_cast<std::size_t>(1 - level.lit)];
        level.other_ready = false;
    }
    level.walking = true;
    const int by = colours.move->step * kDacScale;
    const presentation::Picture& from = level.picture().compose(layers, page, colours.move->from, style, at, hud);
    if (colours.at_once) level.other_ready = true;
    if (!level.other_ready && (layers.page == 0 || layers.page != level.readied_page)) {
        level.other_ready = other->prepare(layers, page, colours.move->to, style, at, hud, enhance::parallel_row_threads());
        level.readied_page = layers.page;
    }
    if (level.other_ready) {
        presentation::walk_colours(from, other->compose(layers, page, colours.move->to, style, at, hud), by, level.walked);
    } else {
        presentation::walk_by_palette(from, colours.move->from, colours.move->to, by, level.walked);
    }
    return level.walked;
}

presentation::Overlay overlay_of(const presentation::MenuCanvas* over) { return over != nullptr ? presentation::overlay_of(*over) : presentation::Overlay{}; }

// The page's layers, in `area`. False if it has none.
bool layers_of(const Session& game, Area area, const std::string& backdrop_fill, EnhancedLevel& level, systems::SceneLayers& out) {
    return level_layers(game, area, backdrop_fill, level, out, game.state_for_report().front_page);
}

}  // namespace

bool level_layers(const Session& game, Area area, const std::string& backdrop_fill, EnhancedLevel& level, systems::SceneLayers& out, std::uint16_t page) {
    if (!game.shows_a_level()) return false;
    const std::pair<int, int> level_at{game.level_index(), game.entered_level()};
    if (level_at != level.neighbours_of) {
        level.neighbours = {};
        level.images.forget_status();
    }
    if (!systems::scene_layers(game.video(), game.data(), page, level.images, out)) return false;
    const auto map = [&](int col, int row) { return game.level().map_at(static_cast<std::uint16_t>(row), static_cast<std::uint16_t>(col)); };
    level.neighbours_of = level_at;
    systems::widen(game.video(), game.data(), map, world_area(game, area, backdrop_fill), out, level.images, &level.neighbours);
    return true;
}

presentation::PictureRows EnhancedLevel::take_changed() {
    presentation::PictureRows rows = picture().take_changed();
    const presentation::PictureRows other = pictures[static_cast<std::size_t>(1 - lit)].take_changed();
    rows.include(other.top, other.bottom);
    if (walking || whole_next) rows = {0, walked.height};
    if (whole_next) walked = {};  // the walk's over, and its last rows are asked for
    whole_next = false;
    return rows;
}

void EnhancedLevel::share_budget() {
    const std::size_t all = presentation::kept_budget();
    const std::array<std::size_t, 2> held{pictures[0].kept().bytes, pictures[1].kept().bytes};
    peak_bytes = std::max(peak_bytes, held[0] + held[1]);
    pictures[0].keep_within(all - std::min(all, held[1]));
    pictures[1].keep_within(all - std::min(all, held[0]));
}

presentation::LayeredPicture::Kept EnhancedLevel::kept() const {
    presentation::LayeredPicture::Kept both = pictures[0].kept();
    const presentation::LayeredPicture::Kept other = pictures[1].kept();
    both.parts += other.parts;
    both.bytes += other.bytes;
    both.peak_bytes = std::max({peak_bytes, both.bytes, both.peak_bytes, other.peak_bytes});
    for (std::size_t i = 0; i < both.made.size(); ++i) both.made[i] += other.made[i];
    both.made_ahead += other.made_ahead;
    both.shown_ahead += other.shown_ahead;
    both.sprites_made_ahead += other.sprites_made_ahead;
    both.sprites_shown_ahead += other.sprites_shown_ahead;
    return both;
}

void EnhancedLevel::forget_between() {
    whole = {};
    map = {};
    whole_wide = {};
    rise = {};
    risen = {};
    whole_dressed = {};
    sides = {};
    walk_back = {};
    walk_sides = {};
    walk_page = {};
    wiped = {};
}

systems::PictureArea world_area(const Session& game, Area area, const std::string& backdrop_fill) {
    constexpr int kStatusRows = 24;
    // The level's own colours, not the page's: a fade would turn everything black.
    return {area.first, area.second - kStatusRows, systems::columns_in_reach(game.state_for_report()), systems::rows_in_reach(game.data()),
            systems::black_colours(game.level().palette()), backdrop_fill};
}

namespace {

// The effects' words and scores made ahead of the first picture that shows them, a step a page until all are: a sprite read, or a
// banner made from one, never both. On the A12 at x2 a read is 4.5 ms and 100.000's banner 6.7, together more than a busy page spares.
void warm_a_banner(const Session& game, EnhancedLevel& level, const std::vector<std::uint8_t>& palette, const presentation::PictureStyle& style, const presentation::StatusHud& hud) {
    if (!hud.ready()) return;
    for (const std::uint16_t frame : presentation::banner_frames()) {
        const bool read = level.images.has_sprite(frame, false, 0);
        const systems::LayerImage& image = level.images.sprite(game.video(), game.data(), frame, false, 0);
        if (!read || level.picture().warm_banner(image, frame, palette, style, hud)) return;
    }
}

}  // namespace

const presentation::Picture& enhanced_page(const Session& game, const presentation::PictureStyle& style, EnhancedLevel& level, Area area, const PlayText& text) {
    systems::SceneLayers layers;
    if (!layers_of(game, area, style.backdrop_fill, level, layers)) return whole_page(game, style, level, area, text);
    const std::optional<Session::ColourMove> move = move_showing(game.colour_move(), game.palette());
    return level_picture(level, layers, game.page(), {game.palette(), move, true}, style, presentation::placed(layers, presentation::style_scale(style)), status_hud_of(text));
}

// The bar's values drawn again in a vector face, at the picture's scale, when the run has one: nothing otherwise, so the bar stays
// the page's own.
presentation::StatusHud status_hud_of(const PlayText& text) {
    presentation::StatusHud hud;
    if (text.hd()) {
        hud.face = text.bar != nullptr ? text.bar : text.body;
        hud.scale = text.scale;
    }
    return hud;
}

const presentation::Picture& EnhancedView::take(const Session& game, const presentation::PictureStyle& style, Area area, const PlayText& text) {
    begin_take();
    text_ = text;
    wiping_ = false;
    if (const std::optional<systems::LevelEnd::Circle> circle = game.closing()) {
        const presentation::Picture& closed = take_close(*circle, game, style);
        if (closed.width != 0) return closed;
    }
    systems::SceneLayers now;
    bool layered = false;
    {
        const presentation::Timed timed(presentation::Stage::Layers);
        layered = layers_of(game, area, style.backdrop_fill, level_, now);
    }
    layered_ = layered;
    settle(layered);
    if (const systems::MapScreen* map = layered ? nullptr : game.map_shown()) return take_map(*map, game, style, area);
    if (const systems::MotifScreen* motif = layered ? nullptr : game.motif_shown()) return take_motif(*motif, game, style, area);
    if (const systems::GameOverScreen* over = layered ? nullptr : game.game_over_shown()) return take_rise(*over, game, style, area);
    if (const systems::TitleSequence* title = layered ? nullptr : game.walk_shown()) return take_walk(*title, game, style, area);
    const bool sized = area.first > core::IndexedFrame::kWidth || area.second > core::IndexedFrame::kHeight;
    if (const core::Scene::Wipe& wipe = game.video().scene.wipe; !layered && sized && wipe.kind != core::Scene::Wipe::Kind::None && game.shows_a_level()) {
        const presentation::Picture& wiped = take_wipe(wipe, game, style, area);
        if (wiped.width != 0) return wiped;
    }
    wipe_kept_ = false;
    slide_ = Slide::None;
    if (!layered) {
        shown_.clear();
        moving_ = false;
        return whole_page(game, style, level_, area, text);
    }
    const std::pair<int, int> level_at{game.level_index(), game.entered_level()};
    const bool same_level = !shown_.empty() && level_at == level_at_;
    if (same_level && same_places(shown_.front(), now)) {
        shown_.front() = std::move(now);  // the same page again: it goes on as it was
    } else if (style.smooth && same_level && presentation::follows(shown_.front(), now)) {
        moves_.next(now);
        shown_.push_front(std::move(now));
        shown_.resize(std::min(shown_.size(), 2 + presentation::kEarlierPages));
        moving_ = true;
    } else {
        moves_.start(now);
        shown_.clear();
        shown_.push_front(std::move(now));
        moving_ = false;
    }
    drawn_ = shown_.front();
    for (std::size_t i = 1; i < shown_.size(); ++i) presentation::add_tiles_from(shown_[i], drawn_);  // their edges are a chunk's neighbours too
    drawn_.page = ++pages_taken_;
    level_at_ = level_at;
    page_ = game.page();
    palette_ = game.palette();
    colour_move_ = move_showing(game.colour_move(), palette_);
    style_ = style;
    ahead_.from(game, area);
    if (!colour_move_) warm_a_banner(game, level_, palette_, style_, status_hud_of(text_));
    return towards_first();
}

// A level's picture for a second and more: the others, kept for their moments, are forgotten. Not at once, in case a page of the
// level's drawn without layers comes between.
void EnhancedView::settle(bool layered) {
    constexpr int kSettled = 32;
    level_pages_ = layered ? level_pages_ + 1 : 0;
    if (level_pages_ != kSettled) return;
    level_.forget_between();
    frozen_ = {};
    closed_ = {};
    wipe_base_ = {};
}

// The map's pan, a pixel a step, and the choice screen's pattern, 4 pixels a step, go between steps at the display's rate as a level's
// camera does.
const presentation::Picture& EnhancedView::slide_to(Slide slide, std::pair<double, double> place, int width) {
    shown_.clear();
    const auto near = [](double a, double b) { return std::abs(a - b) <= presentation::kFarthestMove; };
    moving_ = style_.smooth && slide_ == slide && place != slide_to_ && near(place.first, slide_to_.first) && near(place.second, slide_to_.second);
    slide_from_ = moving_ ? slide_to_ : place;
    slide_to_ = place;
    slide_width_ = width;
    slide_ = slide;
    if (held_) return unshown_;
    return towards_first();
}

const presentation::Picture& EnhancedView::take_map(const systems::MapScreen& map, const Session& game, const presentation::PictureStyle& style, Area area) {
    style_ = style;
    set_map_strip(map, game, style, level_);
    return slide_to(Slide::Map, {map_left(map, area), 0.0}, map_width(area));
}

const presentation::Picture& EnhancedView::take_motif(const systems::MotifScreen& motif, const Session& game, const presentation::PictureStyle& style, Area area) {
    style_ = style;
    palette_ = game.palette();
    motif_ = &motif;
    const Area screen = presentation::screen_area(area);
    slide_height_ = screen.second;
    const std::pair<int, int> place = motif.pattern_place();
    return slide_to(Slide::Motif, {place.first, place.second}, screen.first);
}

// cs:9b23's game over: the picture rising behind the letters and the things going round, at the display's rate, its sides colour 0.
// The strip's upscaled once; the bar is the page's, and the sprites are drawn again over the picture where the page has them.
const presentation::Picture& EnhancedView::take_rise(const systems::GameOverScreen& over, const Session& game, const presentation::PictureStyle& style, Area area) {
    constexpr int kWide = core::IndexedFrame::kWidth, kTall = core::IndexedFrame::kHeight;
    style_ = style;
    layered_ = false;
    shown_.clear();
    palette_ = game.palette();
    const int scale = presentation::style_scale(style);
    level_.rise.set(over.strip().data(), kWide, kTall * 2, palette_, style);
    const core::IndexedFrame page = game.page();
    presentation::edged(bar_of(game, page, style, level_, status_hud_of(text_)), map_width(area) * scale, rise_bar_);
    rise_sprites_.clear();
    const core::Scene& scene = game.video().scene;
    if (scene.sprites_page == game.state_for_report().front_page) {
        for (const core::SceneOp& op : scene.kept_sprites) {
            const systems::LayerImage& image = level_.images.sprite(game.video(), game.data(), op.frame, op.flipped, op.look);
            rise_sprites_.push_back({&image, op.left, op.bottom - image.height});
        }
    }
    const std::uint8_t zero = 0;
    std::memcpy(&outside_, presentation::picture_of(&zero, 1, 1, palette_).rgba.data(), sizeof(outside_));
    return slide_to(Slide::Rise, {over.rise(), 0.0}, map_width(area));
}

const presentation::Picture& EnhancedView::rise_at(double rise) {
    const int scale = presentation::style_scale(style_);
    const int side = (slide_width_ - core::IndexedFrame::kWidth) / 2;
    const int above = systems::GameOverScreen::kRiseRows * scale;
    const presentation::Picture& band = level_.rise.window(-side, rise, slide_width_, systems::GameOverScreen::kRiseRows);
    presentation::Picture& out = level_.risen;
    out.width = band.width;
    out.height = above + rise_bar_.height;
    out.rgba = band.rgba;
    out.rgba.insert(out.rgba.end(), rise_bar_.rgba.begin(), rise_bar_.rgba.end());
    const presentation::Clip view{0, above, 0, out.width};
    for (const KeptSprite& sprite : rise_sprites_) {
        presentation::blit(out, level_.picture().element(*sprite.image, palette_, style_), (side + sprite.left) * scale, sprite.top * scale, view, false);
    }
    return out;
}

// cs:31f4's close-in, on the level's own wide picture as it was last shown, bar and all: the circle cut at the picture's pixels, its
// radius going down between steps at the display's rate, and the margins closed too.
const presentation::Picture& EnhancedView::take_close(const systems::LevelEnd::Circle& circle, const Session& game, const presentation::PictureStyle& style) {
    level_pages_ = 0;
    if (slide_ != Slide::Close) {
        slide_ = Slide::None;
        moving_ = false;
        frozen_ = drawn_.page != 0 ? towards(1.0) : presentation::Picture{};
        close_centre_ = {circle.x - drawn_.pan_x, circle.y - drawn_.pan_y};
    }
    if (frozen_.width == 0) return frozen_;
    style_ = style;
    layered_ = false;
    const std::uint8_t zero = 0;
    std::memcpy(&outside_, presentation::picture_of(&zero, 1, 1, game.palette()).rgba.data(), sizeof(outside_));
    return slide_to(Slide::Close, {circle.radius, 0.0}, 0);
}

void EnhancedView::begin_take() {
    late_ = std::exchange(late_next_, 0.0);
    held_ = std::exchange(held_next_, false);
    first_ = 0.0;
}

// A moving page's or slide's first picture, where things are when it's seen, as the pictures after it: from 0, a level's moves
// showed a refresh later and arrived a page late.
const presentation::Picture& EnhancedView::towards_first() {
    first_ = moving_ ? late_ : 0.0;
    return towards(first_);
}

const presentation::Picture& EnhancedView::towards(double t) {
    const auto between = [&](double from, double to) { return from + t * (to - from); };
    if (slide_ == Slide::Map) return level_.map.window(between(slide_from_.first, slide_to_.first), slide_width_);
    if (slide_ == Slide::Rise) return rise_at(between(slide_from_.first, slide_to_.first));
    if (slide_ == Slide::Walk) return walk_at(t);
    if (slide_ == Slide::Wipe) return wipe_at(between(slide_from_.first, slide_to_.first));
    if (slide_ == Slide::Close) {
        const double radius = between(slide_from_.first, slide_to_.first);
        presentation::close_in(frozen_, presentation::style_scale(style_), {close_centre_.first, close_centre_.second, radius}, outside_, closed_);
        return closed_;
    }
    if (slide_ == Slide::Motif) {
        const auto by = [&](double from, double to) { return static_cast<int>(std::lround(between(from, to) - to)); };
        return motif_page(*motif_, palette_, style_, level_, {by(slide_from_.first, slide_to_.first), by(slide_from_.second, slide_to_.second)}, {slide_width_, slide_height_});
    }
    const int scale = presentation::style_scale(style_);
    const presentation::Placement at = moving_ ? presentation::placed_between(shown_[1], drawn_, t, scale, moves_) : presentation::placed(drawn_, scale);
    shown_view_ = {at.view_x / scale, at.view_y / scale};
    return level_picture(level_, drawn_, page_, {palette_, colour_move_, false}, style_, at, status_hud_of(text_));
}

// What's over a picture, drawn again where it has the view if it's a level's and that's asked for.
const presentation::MenuCanvas* over_where(const EnhancedView& view, const presentation::MenuCanvas* over) {
    if (!view.over_at() || !view.layered()) return over;
    const auto [x, y] = view.shown_view();
    return view.over_at()(x, y);
}

void show_game_page(presentation::Presenter& presenter, const Session& game, EnhancedView& view, const presentation::MenuCanvas* over, const PlayText& text) {
    if (presenter.style().enhanced) {
        const Area area = presenter.style().wide ? presenter.picture_area() : kGameArea;
        const presentation::Picture& picture = view.take(game, presenter.style(), area, text);
        const presentation::PictureChange changed{view.take_changed()};
        // A still page's changed parts too: a fade's step changes a band of rows and the sides, and uploading the rest again cost the
        // A12 3 ms a page.
        const presentation::PictureChange still = view.take_still_changed(picture);
        const presentation::Overlay overlay = overlay_of(over_where(view, over));
        const presentation::Overlay* under = overlay.empty() ? nullptr : &overlay;
        presenter.show_picture(picture, under, view.layered() ? &changed : view.shows_still(picture) ? &still : nullptr);
    } else {
        const presentation::Overlay overlay = overlay_of(over);
        presenter.show(game.page(), game.palette(), overlay.empty() ? nullptr : &overlay);
    }
}

namespace {
// Whether to draw another picture between pages at `at`, `between_work` its time to its present: while a refresh is left before the page
// is due, and, short of one, where it fills a refresh that would show the last picture again (laetoli finding 0084).
bool another_between(const presentation::Presenter& presenter, double at, double between_work, double due, double page_work) {
    return at + presenter.refresh_seconds() < due || presentation::fills_refresh(presenter.refreshes(), at, between_work, due, page_work);
}
}  // namespace

void wait_moving(presentation::Presenter& presenter, EnhancedView& view, presentation::Ticker& ticker, double seconds, const presentation::MenuCanvas* over,
                 double page_work) {
    view.make_ahead(presenter.presented_at() + presenter.refresh_seconds() / 2 - presentation::Ticker::now());  // the page just presented
    if (view.moving() && presenter.style().enhanced) {
        const double start = ticker.deadline();  // when the page was due, so a page shown late goes on from where it was shown
        const double due = ticker.due(seconds);
        const double frame = presenter.refresh_seconds();
        // Each picture is where things will be when it's seen, a refresh after the one before.
        double at = presentation::Ticker::now();
        double between_work = page_work;  // till one's drawn: a page's takes longer
        for (int k = 1; another_between(presenter, at, between_work, due, page_work); ++k) {
            const presentation::Picture& picture = view.towards(presentation::between_pages(view.first_shown(), k, frame, due - start));
            const presentation::PictureChange changed{view.take_changed()};
            const presentation::Overlay overlay = overlay_of(over_where(view, over));
            presenter.show_picture(picture, overlay.empty() ? nullptr : &overlay, view.layered() ? &changed : nullptr);
            between_work = presenter.submitted_at() - at;
            view.make_ahead(presenter.presented_at() + frame / 2 - presentation::Ticker::now());
            presentation::Ticker::sleep_until(std::min(at + frame, due));
            at = presentation::Ticker::now();
        }
    }
    view.arrived();
    ticker.wait(seconds);
}

}  // namespace app
