// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include "app/enhanced_view.hpp"
#include "app/play_loop.hpp"
#include "presentation/hd_text.hpp"
#include "presentation/picture.hpp"
#include "presentation/presenter.hpp"

namespace app {

// The bundled faces, and what a run draws with: HD when the style is Enhanced and both loaded, else the page's own.
struct PlayFonts {
    presentation::HdText body, display;  // display's the bar's face too

    void load();

    PlayText text_for(const presentation::PictureStyle& style, int width, int height) const {
        PlayText text;
        if (!style.enhanced || !body.ok() || !display.ok()) return text;
        text.body = &body;
        text.display = &display;
        text.bar = &display;
        text.scale = presentation::style_scale(style);
        if (style.wide) {
            text.width = width;
            text.height = height;
        }
        return text;
    }

    PlayText text_for(const presentation::Presenter& presenter) const {
        const auto area = presenter.style().wide ? presenter.picture_area() : Area{320, 200};
        return text_for(presenter.style(), area.first, area.second);
    }
};

}  // namespace app
