// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "app/scene_check.hpp"

#include "systems/scene_draw.hpp"

namespace app {

// With nearest scaling, the layers upscaled one by one are the page's own upscale.
void SceneCheck::check_upscaled(const Session& game) {
    constexpr int kScale = 2, kDrawnRows = 199;
    systems::SceneLayers layers;
    if (!systems::scene_layers(game.video(), game.data(), game.state_for_report().front_page, images_, layers)) return;
    presentation::PictureStyle nearest;
    nearest.enhanced = true;
    nearest.profile = "retro";
    nearest.scale = kScale;
    const core::IndexedFrame page = systems::compose(layers);
    const presentation::Picture mine = layered_.compose(layers, page, game.palette(), nearest);
    const presentation::Picture theirs = presentation::styled(presentation::picture_of(game.page(), game.palette()), nearest);
    const auto rows = static_cast<std::size_t>(kDrawnRows * kScale) * static_cast<std::size_t>(theirs.width) * 4;
    for (std::size_t i = 0; i < rows; ++i) {
        if (mine.rgba[i] == theirs.rgba[i]) continue;
        if (nearest_differ_++ == 0) nearest_first_ = "page " + std::to_string(pages_) + ", pixel " + std::to_string(i / 4 % static_cast<std::size_t>(theirs.width)) + "," + std::to_string(i / 4 / static_cast<std::size_t>(theirs.width));
        return;
    }
}

void SceneCheck::check(const Session& game) {
    constexpr int kPageBytes = 8000, kRowBytes = 0x28;
    const int at = systems::scene_differs(game.video(), game.data(), game.state_for_report().front_page);
    if (at == -2) return;
    ++pages_;
    const int layered = systems::layers_differ(game.video(), game.data(), game.state_for_report().front_page, images_);
    check_upscaled(game);
    const int unlike = systems::tiles_unlike_map(game.video(), game.data(), game.state_for_report().front_page, [&](int col, int row) {
        return game.level().map_at(static_cast<std::uint16_t>(row), static_cast<std::uint16_t>(col));
    });
    if (unlike > 0 && map_unlike_ == 0) map_first_ = "page " + std::to_string(pages_) + ", " + std::to_string(unlike) + " tiles";
    map_unlike_ += std::max(unlike, 0);
    if (layered >= 0 && layers_differ_++ == 0) layers_first_ = "page " + std::to_string(pages_) + ", pixel " + std::to_string(layered % 320) + "," + std::to_string(layered / 320);
    if (at < 0 || differ_++ != 0) return;
    const int byte = at % kPageBytes;
    first_ = "page " + std::to_string(pages_) + ", plane " + std::to_string(at / kPageBytes) + ", row " + std::to_string(byte / kRowBytes) + ", byte " + std::to_string(byte % kRowBytes);
}

}  // namespace app
