// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "app/enhanced_view.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <vector>

#include "presentation/layered_draw.hpp"
#include "presentation/motion.hpp"

namespace app {
namespace {

// The sprites' own colours. The walk draws them on MENU2 in its colours, whose entry 5 is a blue where every level's is the mouths'
// red; here they're in level 1's 16, as a level shows them. The colours stay put through the walk: its fades are before and after.
std::vector<std::uint8_t> sprite_colours(const core::ProgramData& data, std::vector<std::uint8_t> palette) {
    constexpr std::uint16_t kLevelColours = 0x2d00;  // cs:0ba0's table, a word a level
    constexpr std::size_t kBytes = 48;
    const std::uint16_t first = data.word(kLevelColours);
    palette.resize(std::max(palette.size(), kBytes));
    for (std::size_t i = 0; i < kBytes; ++i) palette[i] = data.byte(static_cast<std::uint16_t>(first + i));
    return palette;
}

}  // namespace

// cs:8f2d's walk: MENU2 upscaled once, as big as the area, and the sprites each page draws over it drawn again from their own pictures,
// each going from where the page before had its record to where this one has it at the display's rate, and in a level's colours.
const presentation::Picture& EnhancedView::take_walk(const systems::TitleSequence& title, const Session& game, const presentation::PictureStyle& style, Area area) {
    const bool walking_on = slide_ == Slide::Walk && style_ == style;
    style_ = style;
    layered_ = false;
    shown_.clear();
    palette_ = game.palette();
    walk_colours_ = sprite_colours(game.data(), palette_);
    const int scale = presentation::style_scale(style);
    const core::IndexedFrame back = title.walk_back();
    const presentation::Picture& upscaled = level_.walk_back.styled(back.pixels.data(), core::IndexedFrame::kWidth, core::IndexedFrame::kHeight, palette_, style);
    const Area screen = area.first <= core::IndexedFrame::kWidth && area.second <= core::IndexedFrame::kHeight ? kGameArea : presentation::screen_area(area);
    walk_filled_ = &level_.walk_sides.fill({back.pixels.data(), core::IndexedFrame::kWidth, core::IndexedFrame::kHeight, &palette_, &level_.walk_back}, upscaled, screen.first * scale, screen.second * scale);
    std::vector<KeptSprite> now;
    const core::Scene& scene = game.video().scene;
    if (scene.sprites_page == game.state_for_report().front_page) {
        for (const core::SceneOp& op : scene.kept_sprites) {
            if (op.margin) continue;  // past the screen: the page never has it
            const systems::LayerImage& image = level_.images.sprite(game.video(), game.data(), op.frame, op.flipped, op.look);
            now.push_back({&image, op.left, op.bottom - image.height, op.slot});
        }
    }
    const auto same = [](const KeptSprite& a, const KeptSprite& b) { return a.image == b.image && a.left == b.left && a.top == b.top && a.slot == b.slot; };
    if (walking_on && std::equal(now.begin(), now.end(), walk_sprites_.begin(), walk_sprites_.end(), same)) return walk_at(0.0);  // the same page again
    walk_from_ = walking_on ? std::move(walk_sprites_) : std::vector<KeptSprite>{};
    walk_sprites_ = std::move(now);
    moving_ = style.smooth && !walk_from_.empty();
    slide_ = Slide::Walk;
    return walk_at(0.0);
}

const presentation::Picture& EnhancedView::walk_at(double t) {
    const int scale = presentation::style_scale(style_);
    presentation::Picture& out = level_.walk_page;
    out = *walk_filled_;
    const int left = (out.width - core::IndexedFrame::kWidth * scale) / 2;
    const int top = (out.height - core::IndexedFrame::kHeight * scale) / 2;
    const presentation::Clip screen{top, top + core::IndexedFrame::kHeight * scale, left, left + core::IndexedFrame::kWidth * scale};
    for (const KeptSprite& sprite : walk_sprites_) {
        double x = sprite.left;
        double y = sprite.top;
        const auto from = std::find_if(walk_from_.begin(), walk_from_.end(), [&](const KeptSprite& f) { return f.slot == sprite.slot && sprite.slot != 0xffff; });
        if (moving_ && from != walk_from_.end() && std::abs(sprite.left - from->left) <= presentation::kFarthestMove && std::abs(sprite.top - from->top) <= presentation::kFarthestMove) {
            x = from->left + t * (sprite.left - from->left);
            y = from->top + t * (sprite.top - from->top);
        }
        const presentation::Picture& picture = level_.picture().element_in(*sprite.image, walk_colours_, style_);
        presentation::blit(out, picture, left + static_cast<int>(std::lround(x * scale)), top + static_cast<int>(std::lround(y * scale)), screen, false);
    }
    return out;
}

}  // namespace app
