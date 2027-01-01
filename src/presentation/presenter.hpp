// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

#include "core/planar.hpp"
#include "presentation/canvas.hpp"
#include "presentation/picture.hpp"
#include "presentation/ticker.hpp"

struct SDL_Window;
struct SDL_Renderer;
struct SDL_Texture;
union SDL_Event;

namespace presentation {

// Where a picture `width` by `height` goes in an output `out_width` by `out_height`: centred, as big as fits with its shape kept, and by a
// whole number if `whole` and one fits. As `shape` says: its own; 4:3, as `width` by three quarters of it would be kept; or the output.
struct Placed {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
};
Placed fitted(int out_width, int out_height, int width, int height, bool whole, Shape shape = Shape::Keep);

// For widescreen, how much of the world a picture shows in an output `out_width` by `out_height`, in the game's pixels with the status
// bar: the output at the largest whole scale 320 by 200 fits, or, where that's more than kMostWide by kMostTall, at the scale that brings
// it within them, so the output is still filled. Never less than 320 by 200.
inline constexpr int kMostWide = 768;
inline constexpr int kMostTall = 344;
std::pair<int, int> world_area(int out_width, int out_height);

// For a screen that isn't a level's in an `area` from world_area: its shape, the screen's 320 across or its 200 down, whichever meets
// the edges first, so the picture is whole and as big as the window lets it be. The rest is filled round it.
std::pair<int, int> screen_area(std::pair<int, int> area);

// The one way a frame reaches the screen: Classic's by whole numbers, Enhanced's as big as it fits.
class Presenter {
public:
    static constexpr int kWidth = core::IndexedFrame::kWidth;
    static constexpr int kHeight = core::IndexedFrame::kHeight;
    explicit Presenter(const std::string& title);
    ~Presenter();
    Presenter(const Presenter&) = delete;
    Presenter& operator=(const Presenter&) = delete;

    bool ok() const { return renderer_ != nullptr; }
    // overlay, if any, is the game's pixels in ARGB, drawn over it at the picture's own size.
    void show(const core::IndexedFrame& frame, const std::vector<std::uint8_t>& palette, const Overlay* overlay = nullptr);
    // A picture of another size, in its own colours: mode 12h's at the game's end.
    void show_big(const std::vector<std::uint8_t>& pixels, int width, int height, const std::vector<std::uint8_t>& palette, const Overlay* overlay = nullptr);
    void set_title(const std::string& title);
    // Classic or Enhanced, from the next picture on.
    // Widescreen turned on or off reshapes a window that isn't fullscreen: the desktop's shape, or the game's.
    void set_style(const PictureStyle& style);
    const PictureStyle& style() const { return style_; }
    // A picture made elsewhere, already in the style: Enhanced's from a level's layers.
    // In the style's scale: its size over that is its size in the window's pixels of the game, 320 by 200 or, for widescreen, more.
    // With `changed`, the same picture as the last shown but for those parts: only they go to the display again. A picture that isn't
    // the last shown goes whole.
    void show_picture(const Picture& picture, const Overlay* overlay = nullptr, const PictureChange* changed = nullptr);
    // For widescreen, world_area of the window's output.
    std::pair<int, int> picture_area() const;
    // Whether the next picture is left unshown, when the display can't show every page: the texture and the screen are left as they
    // are, and the one after goes whole. Never while what's shown is hashed.
    void hold_next(bool hold) { hold_ = hold && shown_hash_ == nullptr; }
    bool holding() const { return hold_; }
    // How long the last present waited for the display: none if it was held.
    double swap_seconds() const { return swap_seconds_; }
    // When a picture presented at `when` is first seen: the refresh after it, as the last present's end gives them.
    double seen_after(double when) const;
    // When the last present ended, the picture's first refresh.
    double presented_at() const { return presented_at_; }
    // When the last present was handed its picture, the work for it done.
    double submitted_at() const { return submitted_at_; }
    // Where a present waits for the picture before it to be shown (KMSDRM), so one that waited ended at a refresh: where the picture
    // last presented is seen, the first refresh at least the lead after its present, and the lead, how long before a refresh a picture
    // must be presented to make it, as presents have shown it. Elsewhere, or before any present has waited, `seen` is 0.
    Refreshes refreshes() const;
    // How long the display shows a picture for: 1 over its refresh rate, or a 60th of a second if it doesn't say.
    double refresh_seconds() const;
    // The renderer, the window's and its output's sizes, the refresh and the widescreen area, for a run's report.
    std::string describe() const;
    // A dev aid: from now on, what each present shows is read back and hashed into `into`, for a test to hold the display to.
    void hash_shown(std::uint64_t* into) { shown_hash_ = into; }
    // The whole screen, as Alt+Enter gives.
    void fill_screen();
    // A dev aid: the window's output `width` by `height` pixels, a high-DPI screen's too, as a panel that size, and kept so when
    // widescreen is turned on or off.
    void hold_output_size(int width, int height);
    // Alt+Enter, for fullscreen. True if the event was that.
    bool handle(const SDL_Event& event);

private:
    void finish(const Placed& at, const Overlay* overlay);
    // The picture to the window, at the logical size given, through a texture of its own size.
    void put(const Picture& picture, int logical_width, int logical_height, const Overlay* overlay, const PictureChange* changed = nullptr);
    void upload(const Picture& picture, const PictureChange* changed);
    void hide_idle_cursor();
    void hash_output();

    int cursor_x_ = -1;
    int cursor_y_ = -1;
    std::uint32_t cursor_moved_ms_ = 0;
    SDL_Window* window_ = nullptr;
    SDL_Renderer* renderer_ = nullptr;
    PictureStyle style_;
    StyledCache page_cache_;
    StyledCache big_cache_;
    SDL_Texture* texture_ = nullptr;  // as big as the picture last shown
    int texture_width_ = 0;
    int texture_height_ = 0;
    std::uint64_t* shown_hash_ = nullptr;
    std::vector<std::uint32_t> read_back_;
    const Picture* uploaded_ = nullptr;  // whose pixels the texture holds: null if none's, or they may be lost
    SDL_Texture* overlay_texture_ = nullptr;
    int overlay_width_ = 0;
    int overlay_height_ = 0;
    bool hold_ = false;
    bool size_held_ = false;
    double swap_seconds_ = 0.0;
    double presented_at_ = 0.0;
    double submitted_at_ = 0.0;
    bool waits_for_last_ = false;  // a present waits for the picture before it to be shown
    double refresh_at_ = 0.0;      // the last refresh a present waited for, if they do
    bool waited_ = false;          // the last present
    double lead_ = -1.0;           // none yet
    void learn_lead(double last_presented, bool last_waited);
};

}  // namespace presentation
