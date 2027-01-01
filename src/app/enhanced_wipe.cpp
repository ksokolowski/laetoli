// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "app/enhanced_view.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

#include "presentation/motion.hpp"
#include "systems/draw_frame.hpp"

namespace app {
namespace {

constexpr int kViewMiddleX = core::IndexedFrame::kWidth / 2;
constexpr int kViewMiddleY = systems::kViewHeight / 2;
constexpr int kBandRows = 10;  // cs:3131

std::uint32_t colour_zero(const std::vector<std::uint8_t>& palette) {
    const std::uint8_t zero = 0;
    std::uint32_t colour = 0;
    std::memcpy(&colour, presentation::picture_of(&zero, 1, 1, palette).rgba.data(), sizeof(colour));
    return colour;
}

void fill(presentation::Picture& out, std::pair<int, int> rows, std::pair<int, int> columns, std::uint32_t colour) {
    const int left = std::clamp(columns.first, 0, out.width);
    const int right = std::clamp(columns.second, 0, out.width);
    if (left >= right) return;
    const std::vector<std::uint32_t> run(static_cast<std::size_t>(right - left), colour);
    for (int y = std::max(rows.first, 0); y < std::min(rows.second, out.height); ++y) {
        std::memcpy(out.rgba.data() + (static_cast<std::size_t>(y) * out.width + left) * 4, run.data(), run.size() * 4);
    }
}

// cs:30c6's bands at `step`, which may be between two of the game's, over the world's rows: as far through those above the view's
// middle, and below it, as the game's are through its own 88. With no more world than the game's view, they're the game's rows.
void close_bands(presentation::Picture& out, int world_rows, int middle, double step, std::uint32_t colour) {
    const double through = std::clamp(kBandRows * (step + 1) / kViewMiddleY, 0.0, 1.0);
    const int top = static_cast<int>(std::lround(through * middle));
    const int bottom = world_rows - static_cast<int>(std::lround(through * (world_rows - middle)));
    fill(out, {0, top}, {0, out.width}, colour);
    fill(out, {bottom, world_rows}, {0, out.width}, colour);
}

// cs:3054's columns at `step`: the game's from 160 - 16 step to 176 + 16 step, so as far through the picture's columns either side
// of the view's middle. Before the first step it's all black; whole once the open is.
void open_columns(presentation::Picture& out, int world_rows, int middle, double step, std::uint32_t colour) {
    if (step >= systems::kRevealSteps) return;
    const int left = static_cast<int>(std::lround(middle * (1.0 - step / systems::kRevealSteps)));
    const int right = middle + static_cast<int>(std::lround((out.width - middle) * std::max(0.0, (step + 1) / systems::kRevealSteps)));
    fill(out, {0, world_rows}, {0, left}, colour);
    fill(out, {0, world_rows}, {std::max(right, left), out.width}, colour);
}

}  // namespace

// The close is drawn over the level's last picture; the open from the view the game drew to the back page, which it reveals. Each
// step goes on from the one before at the display's rate, the first from none.
const presentation::Picture& EnhancedView::take_wipe(const core::Scene::Wipe& wipe, const Session& game, const presentation::PictureStyle& style, Area area) {
    const int scale = presentation::style_scale(style);
    const bool open = wipe.kind == core::Scene::Wipe::Kind::Open;
    if (!open && !wipe_kept_) {
        if (drawn_.page == 0 || !(style_ == style)) return level_.wiped = presentation::Picture{};
        wipe_base_ = towards(1.0);
        wipe_rows_ = drawn_.tall * scale;
        wipe_middle_ = (kViewMiddleY - drawn_.pan_y) * scale;
        wipe_kept_ = true;
    }
    if (open) {
        systems::SceneLayers layers;
        if (!level_layers(game, area, style.backdrop_fill, level_, layers, game.state_for_report().back_page)) return level_.wiped = presentation::Picture{};
        wipe_base_ = level_.picture().compose(layers, game.page(), game.palette(), style, presentation::placed(layers, scale), status_hud_of(text_));
        wipe_rows_ = layers.tall * scale;
        wipe_middle_ = (kViewMiddleX - layers.pan_x) * scale;
        wipe_kept_ = false;
    }
    wipe_black_ = colour_zero(game.palette());
    layered_ = false;
    wiping_ = true;
    style_ = style;
    const double kind = open ? 1.0 : 0.0;
    if (slide_ == Slide::Wipe && slide_to_ == std::pair<double, double>{wipe.step, kind}) return towards(0.0);  // the same step again: it goes on as it was
    if (slide_ != Slide::Wipe || slide_to_.second != kind) {
        slide_ = Slide::Wipe;
        slide_to_ = {-1.0, kind};
    }
    return slide_to(Slide::Wipe, {wipe.step, kind}, 0);
}

const presentation::Picture& EnhancedView::wipe_at(double step) {
    presentation::Picture& out = level_.wiped;
    out = wipe_base_;
    if (slide_to_.second == 0.0) close_bands(out, wipe_rows_, wipe_middle_, step, wipe_black_);
    else open_columns(out, wipe_rows_, wipe_middle_, step, wipe_black_);
    return out;
}

}  // namespace app
