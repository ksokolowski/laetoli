// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstdint>
#include <string>

#include "app/session.hpp"
#include "presentation/layered.hpp"
#include "systems/scene_layers.hpp"

namespace app {

// The scene of the page showing, drawn back into a copy of the video memory with the drawing's own routines, against the page itself.
// What isn't the same names a draw the scene doesn't hold. A page with no scene, as the title's or a wipe's, isn't counted.
class SceneCheck {
public:
    void check(const Session& game);
    void check_upscaled(const Session& game);
    int pages() const { return pages_; }
    int differ() const { return differ_; }
    const std::string& first() const { return first_; }
    int layers_differ() const { return layers_differ_; }
    const std::string& layers_first() const { return layers_first_; }
    int nearest_differ() const { return nearest_differ_; }
    const std::string& nearest_first() const { return nearest_first_; }
    int map_unlike() const { return map_unlike_; }  // drawn tiles unlike the map's, over all pages
    const std::string& map_first() const { return map_first_; }

private:
    int pages_ = 0;
    int differ_ = 0;
    std::string first_;
    int layers_differ_ = 0;
    std::string layers_first_;
    systems::LayerImages images_;
    presentation::LayeredPicture layered_;
    int nearest_differ_ = 0;
    std::string nearest_first_;
    int map_unlike_ = 0;
    std::string map_first_;
};

}  // namespace app
