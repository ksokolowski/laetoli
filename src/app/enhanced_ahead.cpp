// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
// A level's chunks made before the camera shows them, in the time a present leaves: a page that scrolls onto them finds them made,
// rather than upscaling them on all the cores while the display waits.
#include <algorithm>
#include <array>
#include <cstdlib>
#include <cstring>

#include "app/enhanced_view.hpp"

namespace app {
namespace {

constexpr double kEase = 0.95;  // how fast a time measured slow comes down again
constexpr int kRing = 1;  // chunks out from the picture's: one is 64 of the world's pixels, more than a page scrolls
constexpr int kChunkWorld = systems::kChunkTiles * systems::kTilePixels;

bool ahead_off() {
    static const bool off = [] {
        const char* e = std::getenv("LAETOLI_AHEAD");
        return e != nullptr && std::strcmp(e, "0") == 0;
    }();
    return off;
}

int sign(int v) { return (v > 0) - (v < 0); }
int chunk_of(int world) { return world >= 0 ? world / kChunkWorld : -((-world + kChunkWorld - 1) / kChunkWorld); }

}  // namespace

void EnhancedView::make_ahead(double seconds) {
    if (ahead_off() || !layered_ || wiping_ || level_.walking || colour_move_ || ahead_.game == nullptr) return;
    const std::pair<int, int> view{drawn_.view_x + drawn_.pan_x, drawn_.view_y + drawn_.pan_y};
    if (view != ahead_.view) {
        ahead_.toward = {sign(view.first - ahead_.view.first), sign(view.second - ahead_.view.second)};
        ahead_.view = view;
    }
    if (ahead_.page != pages_taken_) {
        ahead_.page = pages_taken_;
        ahead_.chunks_done = false;
        ahead_.made_all = false;
        queue_sprites_ahead();
    }
    if (ahead_.made_all) return;
    const double until = presentation::Ticker::now() + seconds;
    if (!make_chunks_ahead(until)) return;
    ahead_.made_all = make_sprites_ahead(until);
}

// The frames a page's sprites are likeliest to show next, from how often each came true on the demo: the next frame (48%), the same
// one turned (39%), the one before (36%), the next turned (29%).
void EnhancedView::queue_sprites_ahead() {
    struct Step {
        int frame;
        bool turned;
    };
    constexpr std::array<Step, 4> kSteps{{{1, false}, {0, true}, {-1, false}, {1, true}}};
    ahead_.sprites.clear();
    ahead_.next_sprite = 0;
    for (const Step& step : kSteps) {
        for (const systems::LayerSprite& sprite : drawn_.sprites) {
            const int frame = sprite.frame + step.frame;
            if (frame < 0 || frame > 0xffff) continue;
            const SpriteKey key{static_cast<std::uint16_t>(frame), step.turned != sprite.flipped, sprite.look};
            if (std::find(ahead_.sprites.begin(), ahead_.sprites.end(), key) == ahead_.sprites.end()) ahead_.sprites.push_back(key);
        }
    }
}

bool EnhancedView::make_chunks_ahead(double until) {
    if (ahead_.chunks_done) return true;
    const std::pair<int, int> chunk{chunk_of(ahead_.view.first), chunk_of(ahead_.view.second)};
    if (chunk != ahead_.chunk || level_at_ != ahead_.level_at || ahead_.layers.tiles.size() == 0) {
        const Session& game = *ahead_.game;
        const auto map = [&](int col, int row) { return game.level().map_at(static_cast<std::uint16_t>(row), static_cast<std::uint16_t>(col)); };
        ahead_.layers = drawn_;
        systems::reach_ahead(game.video(), game.data(), map, world_area(game, ahead_.area, style_.backdrop_fill), kRing, ahead_.layers, level_.images);
        ahead_.chunk = chunk;
        ahead_.level_at = level_at_;
    }
    for (;;) {
        const double now = presentation::Ticker::now();
        if (now + ahead_.chunk_time >= until) {
            ahead_.chunk_time *= kEase;  // a slow one isn't the measure for ever
            return false;
        }
        if (level_.picture().prepare_ahead(ahead_.layers.tiles, kRing, ahead_.toward, 1) == 0) {
            ahead_.chunks_done = true;
            return true;
        }
        ahead_.chunk_time = std::max(presentation::Ticker::now() - now, ahead_.chunk_time * kEase);
    }
}

bool EnhancedView::make_sprites_ahead(double until) {
    const Session& game = *ahead_.game;
    for (; ahead_.next_sprite < ahead_.sprites.size(); ++ahead_.next_sprite) {
        const SpriteKey& key = ahead_.sprites[ahead_.next_sprite];
        if (!systems::sprite_has_picture(game.video(), game.data(), key.frame)) continue;
        const double now = presentation::Ticker::now();
        if (now + ahead_.sprite_time >= until) {
            ahead_.sprite_time *= kEase;
            return false;
        }
        const systems::LayerImage& image = level_.images.sprite(game.video(), game.data(), key.frame, key.flipped, key.look);
        if (level_.picture().prepare_sprite_ahead(image)) ahead_.sprite_time = std::max(presentation::Ticker::now() - now, ahead_.sprite_time * kEase);
    }
    return true;
}

}  // namespace app
