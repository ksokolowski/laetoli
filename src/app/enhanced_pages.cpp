// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
// The pages Enhanced draws whole, not from a level's layers: the map, the choice screen, a wipe's, a reveal's and the summary's, with
// the bar and the summary's words in the run's face where the page has them.
#include "app/enhanced_pages.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <utility>
#include <vector>

#include "presentation/tally_text.hpp"
#include "systems/end_screens.hpp"
#include "systems/level_end.hpp"
#include "systems/motif_screen.hpp"

namespace app {
namespace {


constexpr int kTallyCellWidth = 16, kTallyCellRows = 11;

// What a cell of the summary's text has on the page: the box its glyph's pixels take within it, how many of each colour, and whether
// the page shows it as drawn, with nothing over it.
struct TallyInk {
    int first_x = kTallyCellWidth, last_x = -1, first_y = kTallyCellRows, last_y = -1;
    std::array<int, 16> counts{};
    bool whole = true;
};

TallyInk tally_ink(const core::IndexedFrame& page, const core::IndexedFrame& alone, int left, int top) {
    TallyInk ink;
    for (int y = 0; y < kTallyCellRows; ++y) {
        for (int x = 0; x < kTallyCellWidth; ++x) {
            const std::size_t i = static_cast<std::size_t>(top + y) * core::IndexedFrame::kWidth + static_cast<std::size_t>(left + x);
            ink.whole = ink.whole && page.pixels[i] == alone.pixels[i];
            if (alone.pixels[i] == 0) continue;
            ++ink.counts[alone.pixels[i] & 0xf];
            ink.first_x = std::min(ink.first_x, x);
            ink.last_x = std::max(ink.last_x, x);
            ink.first_y = std::min(ink.first_y, y);
            ink.last_y = std::max(ink.last_y, y);
        }
    }
    return ink;
}

// The summary's letters and digits that show whole on the page, each with the box its ink fills, and taken off the page: they're
// drawn again in the face. One a sprite is passing over stays the page's own.
std::vector<presentation::TallyGlyph> take_tally_glyphs(const Session& game, core::IndexedFrame& page) {
    constexpr int kWidth = core::IndexedFrame::kWidth, kRowBytes = kWidth / 8;
    const core::TallyShown& tally = game.video().scene.tally;
    std::vector<presentation::TallyGlyph> glyphs;
    if (!tally.drawn || tally.page != game.state_for_report().front_page) return glyphs;
    const core::IndexedFrame alone = systems::tally_text_alone(game.video());
    for (const core::TallyCell& cell : tally.cells) {
        const int at = static_cast<std::uint16_t>(cell.at - tally.page);
        const int left = (at % kRowBytes) * 8;
        const int top = at / kRowBytes;
        if (top + kTallyCellRows > core::IndexedFrame::kHeight || left + kTallyCellWidth > kWidth) continue;
        const TallyInk ink = tally_ink(page, alone, left, top);
        if (!ink.whole || ink.last_x < 0) continue;
        for (int y = 0; y < kTallyCellRows; ++y) std::fill_n(page.pixels.begin() + (static_cast<std::ptrdiff_t>(top + y) * kWidth + left), kTallyCellWidth, std::uint8_t{0});
        // The glyph's box is its edge all round, and its shade inside that on the right and below: the face's ink goes in what's left.
        glyphs.push_back({left + ink.first_x + 1, top + ink.first_y + 1, ink.last_x - ink.first_x - 2, ink.last_y - ink.first_y - 2, cell.says, presentation::tally_style(ink.counts, game.palette())});
    }
    return glyphs;
}

// The bar in the run's face over a whole page's picture, if the bar on the page is the one the game's values draw. False if not.
bool dress_bar(const Session& game, const core::IndexedFrame& page, const presentation::PictureStyle& style, EnhancedLevel& level, const presentation::StatusHud& hud) {
    constexpr int kWidth = core::IndexedFrame::kWidth;
    const core::StatusShown& shown = game.video().scene.status;
    if (shown.lives < 0) return false;
    if (std::pair<int, int>{game.level_index(), game.entered_level()} != level.neighbours_of) level.images.forget_status();
    systems::SceneLayers bar;
    level.images.add_status(game.video(), game.data(), shown, bar);
    const auto on_page = page.pixels.begin() + static_cast<std::ptrdiff_t>(systems::kViewHeight) * kWidth;
    if (bar.status.empty() || !std::equal(bar.status.begin(), bar.status.end(), on_page)) return false;
    const int scale = presentation::style_scale(style);
    presentation::blit(level.whole_dressed, level.picture().bar(page, bar, hud, game.palette(), style), 0, systems::kViewHeight * scale, presentation::Clip{}, true);
    return true;
}


}  // namespace

// The bar under a page with no layers: in the run's face, as a level's is, if it's the bar the game's values draw; the page's own
// otherwise.
const presentation::Picture& bar_of(const Session& game, const core::IndexedFrame& page, const presentation::PictureStyle& style, EnhancedLevel& level, const presentation::StatusHud& hud) {
    constexpr int kWidth = core::IndexedFrame::kWidth, kHeight = core::IndexedFrame::kHeight;
    const core::StatusShown& shown = game.video().scene.status;
    systems::SceneLayers bar;
    if (shown.lives >= 0) level.images.add_status(game.video(), game.data(), shown, bar);
    const auto on_page = page.pixels.begin() + static_cast<std::ptrdiff_t>(systems::kViewHeight) * kWidth;
    if (!bar.status.empty() && std::equal(bar.status.begin(), bar.status.end(), on_page)) return level.picture().bar(page, bar, hud, game.palette(), style);
    const presentation::Picture& whole = level.whole.styled(page.pixels.data(), kWidth, kHeight, game.palette(), style);
    const int from = systems::kViewHeight * presentation::style_scale(style);
    level.whole_dressed.width = whole.width;
    level.whole_dressed.height = whole.height - from;
    level.whole_dressed.rgba.assign(whole.rgba.begin() + static_cast<std::ptrdiff_t>(from) * whole.width * 4, whole.rgba.end());
    return level.whole_dressed;
}

// The map image's pixel at the left of a picture as wide as the area: the extra either side of the screen's 320.
double map_left(const systems::MapScreen& map, Area area) {
    const int side = (map_width(area) - core::IndexedFrame::kWidth) / 2;  // whole pixels, as the screen's 320 sits on one
    return map.screen_left() - side;
}

void set_map_strip(const systems::MapScreen& map, const Session& game, const presentation::PictureStyle& style, EnhancedLevel& level) {
    const std::vector<std::uint8_t> pixels = map.image_rows();
    level.map.set(pixels.data(), systems::MapScreen::kImagePixels, core::IndexedFrame::kHeight, game.palette(), style);
}

namespace {

// The map from its whole image, as wide as the area: its margins show the map around the screen, and its right edge isn't cut.
const presentation::Picture& map_page(const systems::MapScreen& map, const Session& game, const presentation::PictureStyle& style, EnhancedLevel& level, Area area) {
    set_map_strip(map, game, style, level);
    return level.map.window(map_left(map, area), map_width(area));
}

}  // namespace

// The choice screen as wide as the area, its pattern going on either side, `dx`, `dy` from where it is.
const presentation::Picture& motif_page(const systems::MotifScreen& motif, const std::vector<std::uint8_t>& palette, const presentation::PictureStyle& style, EnhancedLevel& level,
                                        std::pair<int, int> by, Area size) {
    const std::vector<std::uint8_t> pixels = motif.wide_page(size.first, size.second, by.first, by.second);
    return level.whole.styled(pixels.data(), size.first, size.second, palette, style);
}

namespace {

const presentation::Picture& page_of_its_own(const Session& game, const presentation::PictureStyle& style, EnhancedLevel& level, const PlayText& text) {
    constexpr int kWidth = core::IndexedFrame::kWidth;
    core::IndexedFrame page = game.page();
    const presentation::StatusHud hud = status_hud_of(text);
    const bool face = hud.ready() && game.shows_a_level();
    const std::vector<presentation::TallyGlyph> glyphs = face ? take_tally_glyphs(game, page) : std::vector<presentation::TallyGlyph>{};
    const presentation::Picture& whole = level.whole.styled(page.pixels.data(), kWidth, core::IndexedFrame::kHeight, game.palette(), style, game.fade_colours());
    const int scale = presentation::style_scale(style);
    if (!face || whole.width != kWidth * scale) return whole;
    level.whole_dressed = whole;
    if (!glyphs.empty()) {
        const bool regular = !presentation::kTallyLook.bold && text.body != nullptr && text.body->ok();
        presentation::draw_tally_glyphs(level.whole_dressed, scale, glyphs, regular ? *text.body : *hud.face);
        return level.whole_dressed;
    }
    return dress_bar(game, page, style, level, hud) ? level.whole_dressed : whole;
}

// The summary's sprites where they reach past the game's 320, the friends coming in and going off, drawn in the margins only: the
// page has what's inside.
void draw_summary_margins(const Session& game, const presentation::PictureStyle& style, EnhancedLevel& level, Area area) {
    const core::Scene& scene = game.video().scene;
    if (scene.sprites_page != game.state_for_report().front_page) return;
    const int scale = presentation::style_scale(style);
    const int side = (map_width(area) - core::IndexedFrame::kWidth) / 2;
    presentation::Picture& wide = level.whole_wide;
    const std::array<presentation::Clip, 2> margins{{{0, wide.height, 0, side * scale}, {0, wide.height, (side + core::IndexedFrame::kWidth) * scale, wide.width}}};
    for (const core::SceneOp& op : scene.kept_sprites) {
        const systems::LayerImage& image = level.images.sprite(game.video(), game.data(), op.frame, op.flipped, op.look);
        if (op.left >= 0 && op.left + image.width <= core::IndexedFrame::kWidth) continue;
        const presentation::Picture& picture = level.picture().element(image, game.palette(), style);
        for (const presentation::Clip& clip : margins) presentation::blit(wide, picture, (side + op.left) * scale, (op.bottom - image.height) * scale, clip, false);
    }
}

}  // namespace

// A page with no layers, such as a wipe's, a reveal's or the summary's: upscaled whole. On a level's, the bar is still the run's if
// it's the bar that's there, as on the pages either side, and so are the summary's words.
const presentation::Picture& whole_page(const Session& game, const presentation::PictureStyle& style, EnhancedLevel& level, Area area, const PlayText& text) {
    if (const systems::MapScreen* map = game.map_shown()) return map_page(*map, game, style, level, area);
    if (const systems::MotifScreen* motif = game.motif_shown()) return motif_page(*motif, game.palette(), style, level, {0, 0}, presentation::screen_area(area));
    const presentation::Picture& page = page_of_its_own(game, style, level, text);
    if (area.first <= core::IndexedFrame::kWidth && area.second <= core::IndexedFrame::kHeight) return page;
    // The title's, the castle's, the end's and the other screens drawn whole: what's round them goes on from the picture.
    if (!game.shows_a_level() && game.game_over_shown() == nullptr) {
        const int scale = presentation::style_scale(style);
        const Area screen = presentation::screen_area(area);
        const core::IndexedFrame still = game.page();
        return level.sides.fill({still.pixels.data(), core::IndexedFrame::kWidth, core::IndexedFrame::kHeight, &game.palette(), &level.whole}, page, screen.first * scale, screen.second * scale);
    }
    if (area.first <= core::IndexedFrame::kWidth || !game.in_ending()) return page;
    // The walk in, the summary and the walk out: on black, the page's colour 0, as wide as the picture the close-in was.
    const std::uint8_t zero = 0;
    std::uint32_t fill = 0;
    std::memcpy(&fill, presentation::picture_of(&zero, 1, 1, game.palette()).rgba.data(), sizeof(fill));
    presentation::centred(page, map_width(area) * presentation::style_scale(style), fill, level.whole_wide);
    draw_summary_margins(game, style, level, area);
    return level.whole_wide;
}

}  // namespace app
