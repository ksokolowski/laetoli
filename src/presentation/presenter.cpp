// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "presentation/presenter.hpp"

#include <SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <array>
#include <utility>

#include "presentation/frame_counters.hpp"
#include "presentation/ticker.hpp"

namespace presentation {
namespace {
constexpr int kW = core::IndexedFrame::kWidth;
constexpr int kH = core::IndexedFrame::kHeight;
constexpr Uint32 kCursorIdleMs = 1500;
constexpr double kWaited = 0.001;  // a present that took longer waited for the display; one that didn't takes about 0.1 ms on the A13

// When the driver SDL picks doesn't start, as on some handhelds' firmware, tries each that has a display.
bool init_video() {
    if (SDL_Init(SDL_INIT_VIDEO) == 0) return true;
    for (int i = 0; i < SDL_GetNumVideoDrivers(); ++i) {
        const std::string name = SDL_GetVideoDriver(i);
        if (name == "dummy" || name == "offscreen" || name == "evdev") continue;
        SDL_setenv("SDL_VIDEODRIVER", name.c_str(), 1);
        if (SDL_Init(SDL_INIT_VIDEO) == 0) return true;
    }
    return false;
}

// The largest whole number that fits the desktop, and never below 1.
int desktop_scale() {
    SDL_Rect usable{0, 0, 0, 0};
    if (SDL_GetDisplayUsableBounds(0, &usable) != 0 || usable.w <= 0 || usable.h <= 0) {
        SDL_DisplayMode mode;
        if (SDL_GetDesktopDisplayMode(0, &mode) != 0) return 1;
        usable.w = mode.w;
        usable.h = mode.h;
    }
    return std::max(1, std::min(usable.w / kW, usable.h / kH));
}
}  // namespace

Placed fitted(int out_width, int out_height, int width, int height, bool whole, Shape shape) {
    if (out_width <= 0 || out_height <= 0 || width <= 0 || height <= 0) return {};
    if (shape == Shape::Stretch) return {0, 0, out_width, out_height};
    if (shape == Shape::FourThree) height = width * 3 / 4;
    const int times = std::min(out_width / width, out_height / height);
    double scale = std::min(static_cast<double>(out_width) / width, static_cast<double>(out_height) / height);
    if (whole && times >= 1) scale = times;
    const auto shown_width = static_cast<int>(std::lround(width * scale));
    const auto shown_height = static_cast<int>(std::lround(height * scale));
    return {(out_width - shown_width) / 2, (out_height - shown_height) / 2, shown_width, shown_height};
}

Presenter::Presenter(const std::string& title) {
    if (!init_video()) return;
    SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "0");
    const int scale = desktop_scale();
    // A high-DPI screen's own pixels, as Olduvai: the output's size is in them, and Enhanced's picture reaches them unhalved.
    window_ = SDL_CreateWindow(title.c_str(), SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, kW * scale, kH * scale, SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
    if (window_ == nullptr) return;
    renderer_ = SDL_CreateRenderer(window_, -1, 0);
    const char* driver = SDL_GetCurrentVideoDriver();
    waits_for_last_ = driver != nullptr && SDL_strcasecmp(driver, "KMSDRM") == 0;
}

Presenter::~Presenter() {
    if (overlay_texture_ != nullptr) SDL_DestroyTexture(overlay_texture_);
    if (texture_ != nullptr) SDL_DestroyTexture(texture_);
    if (renderer_ != nullptr) SDL_DestroyRenderer(renderer_);
    if (window_ != nullptr) SDL_DestroyWindow(window_);
    SDL_Quit();
}

void Presenter::set_title(const std::string& title) { SDL_SetWindowTitle(window_, title.c_str()); }

void Presenter::finish(const Placed& at, const Overlay* overlay) {
    if (overlay != nullptr && !overlay->empty()) {
        const int width = overlay->width * overlay->scale;
        const int height = overlay->height * overlay->scale;
        if (overlay_texture_ == nullptr || overlay_width_ != width || overlay_height_ != height) {
            if (overlay_texture_ != nullptr) SDL_DestroyTexture(overlay_texture_);
            overlay_texture_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, width, height);
            overlay_width_ = width;
            overlay_height_ = height;
            // A menu at the style's scale is finer than a Classic one, and is blended down if the window's scale is smaller.
            SDL_SetTextureScaleMode(overlay_texture_, overlay->scale > 1 ? SDL_ScaleModeLinear : SDL_ScaleModeNearest);
        }
        SDL_SetTextureBlendMode(overlay_texture_, SDL_BLENDMODE_BLEND);
        SDL_UpdateTexture(overlay_texture_, nullptr, overlay->pixels, width * static_cast<int>(sizeof(std::uint32_t)));
        const SDL_Rect to{at.x, at.y, at.width, at.height};
        SDL_RenderCopy(renderer_, overlay_texture_, nullptr, &to);
    }
    if (shown_hash_ != nullptr) hash_output();
    {
        const Timed swap(Stage::Swap);
        const double last_presented = presented_at_;
        const bool last_waited = waited_;
        submitted_at_ = Ticker::now();
        SDL_RenderPresent(renderer_);
        presented_at_ = Ticker::now();
        swap_seconds_ = presented_at_ - submitted_at_;
        waited_ = waits_for_last_ && swap_seconds_ > kWaited;
        if (waited_) learn_lead(last_presented, last_waited);
    }
    hide_idle_cursor();
}

// The picture to the texture: whole, or only the parts changed if the texture holds the rest of it already.
void Presenter::upload(const Picture& picture, const PictureChange* changed) {
    const Timed upload(Stage::Upload);
    const int pitch = picture.width * 4;
    if (changed == nullptr || uploaded_ != &picture) {
        SDL_UpdateTexture(texture_, nullptr, picture.rgba.data(), pitch);
    } else {
        for (const PictureRect& r : changed_rects(*changed, picture.width, picture.height)) {
            const SDL_Rect part{r.x, r.y, r.width, r.height};
            SDL_UpdateTexture(texture_, &part, picture.rgba.data() + static_cast<std::ptrdiff_t>(r.y) * pitch + static_cast<std::ptrdiff_t>(r.x) * 4, pitch);
        }
    }
    uploaded_ = &picture;
}

// What's about to be presented, read back from the renderer and mixed into the hash asked for.
void Presenter::hash_output() {
    int width = 0;
    int height = 0;
    if (SDL_GetRendererOutputSize(renderer_, &width, &height) != 0 || width <= 0 || height <= 0) return;
    read_back_.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(height));
    if (SDL_RenderReadPixels(renderer_, nullptr, SDL_PIXELFORMAT_ARGB8888, read_back_.data(), width * static_cast<int>(sizeof(std::uint32_t))) != 0) return;
    for (const std::uint32_t pixel : read_back_) *shown_hash_ = (*shown_hash_ ^ pixel) * 1099511628211ULL;
}

void Presenter::put(const Picture& picture, int logical_width, int logical_height, const Overlay* overlay, const PictureChange* changed) {
    if (std::exchange(hold_, false)) {
        uploaded_ = nullptr;
        swap_seconds_ = 0.0;
        return;
    }
    if (texture_ == nullptr || texture_width_ != picture.width || texture_height_ != picture.height) {
        if (texture_ != nullptr) SDL_DestroyTexture(texture_);
        uploaded_ = nullptr;
        texture_ = SDL_CreateTexture(renderer_, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STREAMING, picture.width, picture.height);
        texture_width_ = picture.width;
        texture_height_ = picture.height;
        // An upscaled picture is finer than the window's pixels may be: it's blended down, not dropped.
        SDL_SetTextureScaleMode(texture_, picture.width == logical_width ? SDL_ScaleModeNearest : SDL_ScaleModeLinear);
    }
    upload(picture, changed);
    const Timed present(Stage::Present);
    int out_width = 0;
    int out_height = 0;
    SDL_GetRendererOutputSize(renderer_, &out_width, &out_height);
    // Classic keeps its pixels whole; Enhanced's picture is already finer than them, so it fills what it can. Widescreen has its shape.
    const Placed at = fitted(out_width, out_height, logical_width, logical_height, !style_.enhanced, style_.enhanced && style_.wide ? Shape::Keep : style_.shape);
    const SDL_Rect to{at.x, at.y, at.width, at.height};
    SDL_RenderClear(renderer_);
    SDL_RenderCopy(renderer_, texture_, nullptr, &to);
    finish(at, overlay);
}

namespace {
// The window's shape for a style: widescreen's the desktop's, the others their picture's; stretch keeps whatever it has.
enum class WindowShape { Game, FourThree, Desktop, Any };
WindowShape window_shape(const PictureStyle& style) {
    if (style.enhanced && style.wide) return WindowShape::Desktop;
    return style.shape == Shape::FourThree ? WindowShape::FourThree : style.shape == Shape::Stretch ? WindowShape::Any : WindowShape::Game;
}
}  // namespace

void Presenter::set_style(const PictureStyle& style) {
    const WindowShape reshape = window_shape(style);
    const WindowShape was = window_shape(style_);
    style_ = style;
    set_colour_look(style.enhanced ? style.look : ColourLook{});
    if (window_ == nullptr || reshape == was || reshape == WindowShape::Any || size_held_ || (SDL_GetWindowFlags(window_) & SDL_WINDOW_FULLSCREEN_DESKTOP) != 0) return;
    SDL_Rect usable{};
    int w = 0;
    int h = 0;
    SDL_GetWindowSize(window_, &w, &h);
    if (SDL_GetDisplayUsableBounds(SDL_GetWindowDisplayIndex(window_), &usable) != 0 || usable.h <= 0) return;
    constexpr double kFourThree = 4.0 / 3.0;
    const double shape = reshape == WindowShape::Desktop ? static_cast<double>(usable.w) / usable.h : reshape == WindowShape::FourThree ? kFourThree : static_cast<double>(kW) / kH;
    SDL_SetWindowSize(window_, std::min(static_cast<int>(std::lround(h * shape)), usable.w), h);
}

std::pair<int, int> world_area(int out_width, int out_height) {
    if (out_width <= 0 || out_height <= 0) return {kW, kH};
    const double w = out_width;
    const double h = out_height;
    const double fits = std::max(std::min(w / kW, h / kH), 1.0);
    // Past the most, a larger scale keeps the window filled; at most `fits`, so the game's own 320 by 200 still fill one way.
    const double scale = std::min(std::max({std::floor(fits), w / kMostWide, h / kMostTall}), fits);
    constexpr double kRounding = 1e-9;  // so 480 over 480/344 is 344, not 343.99…
    const auto across = static_cast<int>(w / scale + kRounding);
    const auto down = static_cast<int>(h / scale + kRounding);
    return {std::clamp(across, kW, kMostWide), std::clamp(down, kH, kMostTall)};
}

std::pair<int, int> screen_area(std::pair<int, int> area) {
    const int w = std::max(area.first, kW);
    const int h = std::max(area.second, kH);
    if (static_cast<long>(w) * kH >= static_cast<long>(h) * kW) return {std::max(kW, static_cast<int>(std::lround(static_cast<double>(kH) * w / h))), kH};
    return {kW, std::max(kH, static_cast<int>(std::lround(static_cast<double>(kW) * h / w)))};
}

std::pair<int, int> Presenter::picture_area() const {
    int w = 0;
    int h = 0;
    if (renderer_ == nullptr || SDL_GetRendererOutputSize(renderer_, &w, &h) != 0) return {kW, kH};
    return world_area(w, h);
}

void Presenter::show_picture(const Picture& picture, const Overlay* overlay, const PictureChange* changed) {
    const int scale = std::max(style_scale(style_), 1);
    put(picture, picture.width / scale, picture.height / scale, overlay, changed);
}

double Presenter::seen_after(double when) const {
    const double frame = refresh_seconds();
    if (presented_at_ <= 0.0 || when <= presented_at_) return std::max(when, presented_at_ + frame);
    return presented_at_ + std::ceil((when - presented_at_) / frame) * frame;
}

// This present waited for the last picture to be shown, so it ended at that picture's refresh. If the last didn't wait itself, whether
// it made the first refresh after it or the one after that moves the lead a step: on the A13 a picture presented less than about 9.5 ms
// before a refresh missed it, one presented 10.5 ms before made it, and a few took longer behind a slow one (laetoli finding 0084).
void Presenter::learn_lead(double last_presented, bool last_waited) {
    constexpr double kStep = 0.00025;
    const double period = refresh_seconds();
    const double after = refresh_after(refresh_at_, last_presented, period);
    refresh_at_ = presented_at_;
    if (last_waited || after <= 0.0) return;
    if (lead_ < 0.0) lead_ = period / 2;
    const double lead = after - last_presented;
    if (std::abs(presented_at_ - after) < period / 4 && lead < lead_) lead_ = std::max(lead_ - kStep, 0.0);
    if (std::abs(presented_at_ - after - period) < period / 4 && lead >= lead_) lead_ = std::min(lead_ + kStep, period);
}

Refreshes Presenter::refreshes() const {
    const Refreshes grid{refresh_at_, std::max(lead_, 0.0), refresh_seconds()};
    constexpr double kKnownFor = 0.25;  // past it, refreshes counted on from the last wait may have drifted
    const bool known = refresh_at_ > 0.0 && presented_at_ - refresh_at_ < kKnownFor;
    return {known ? seen_when(grid, presented_at_) : 0.0, grid.lead, grid.period};
}

double Presenter::refresh_seconds() const {
    constexpr double kUsual = 60.0;
    SDL_DisplayMode mode{};
    const bool known = window_ != nullptr && SDL_GetCurrentDisplayMode(SDL_GetWindowDisplayIndex(window_), &mode) == 0 && mode.refresh_rate > 0;
    return 1.0 / (known ? mode.refresh_rate : kUsual);
}

void Presenter::show(const core::IndexedFrame& frame, const std::vector<std::uint8_t>& palette, const Overlay* overlay) {
    const Picture* styled = nullptr;
    {
        const Timed compose(Stage::Compose);
        styled = &page_cache_.styled(frame.pixels.data(), kW, kH, palette, style_);
    }
    put(*styled, kW, kH, overlay);
}

std::string Presenter::describe() const {
    SDL_RendererInfo info{};
    int window_w = 0, window_h = 0, out_w = 0, out_h = 0;
    if (renderer_ == nullptr || SDL_GetRendererInfo(renderer_, &info) != 0) return "no renderer";
    SDL_GetWindowSize(window_, &window_w, &window_h);
    SDL_GetRendererOutputSize(renderer_, &out_w, &out_h);
    const auto [area_w, area_h] = picture_area();
    char text[256];
    std::snprintf(text, sizeof text, "renderer %s%s, window %dx%d, output %dx%d, refresh %.0f Hz, widescreen area %dx%d", info.name,
                  (info.flags & SDL_RENDERER_PRESENTVSYNC) != 0 ? " with vsync" : "", window_w, window_h, out_w, out_h, 1.0 / refresh_seconds(), area_w, area_h);
    return text;
}

// Twice the page's size already, so half the scale.
void Presenter::show_big(const std::vector<std::uint8_t>& pixels, int width, int height, const std::vector<std::uint8_t>& palette, const Overlay* overlay) {
    PictureStyle style = style_;
    style.scale = std::max(2, style.scale / 2);
    put(big_cache_.styled(pixels.data(), width, height, palette, style), width, height, overlay);
}

void Presenter::fill_screen() { SDL_SetWindowFullscreen(window_, SDL_WINDOW_FULLSCREEN_DESKTOP); }

void Presenter::hold_output_size(int width, int height) {
    size_held_ = true;
    // Pixels a point from the window as it is: asking for the size in points first lets the desktop cut a window taller than the
    // screen, and the cut size gives the wrong ratio.
    int win_w = 0;
    int win_h = 0;
    int out_w = 0;
    int out_h = 0;
    SDL_GetWindowSize(window_, &win_w, &win_h);
    SDL_GetRendererOutputSize(renderer_, &out_w, &out_h);
    const double scale = win_w > 0 && out_w > 0 ? static_cast<double>(out_w) / win_w : 1.0;
    SDL_SetWindowSize(window_, static_cast<int>(std::lround(width / scale)), static_cast<int>(std::lround(height / scale)));
    SDL_SetWindowPosition(window_, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
}

bool Presenter::handle(const SDL_Event& event) {
    // A display that lost its textures has none of the picture: the next goes whole.
    if (event.type == SDL_RENDER_TARGETS_RESET || event.type == SDL_RENDER_DEVICE_RESET) uploaded_ = nullptr;
    if (event.type != SDL_KEYDOWN || (event.key.keysym.mod & KMOD_ALT) == 0) return false;
    if (event.key.keysym.sym != SDLK_RETURN && event.key.keysym.sym != SDLK_KP_ENTER) return false;
    const bool fullscreen = (SDL_GetWindowFlags(window_) & SDL_WINDOW_FULLSCREEN_DESKTOP) == SDL_WINDOW_FULLSCREEN_DESKTOP;
    SDL_SetWindowFullscreen(window_, fullscreen ? 0 : SDL_WINDOW_FULLSCREEN_DESKTOP);
    return true;
}

void Presenter::hide_idle_cursor() {
    int x = 0;
    int y = 0;
    SDL_GetMouseState(&x, &y);
    const Uint32 now = SDL_GetTicks();
    if (cursor_x_ < 0) {  // where it is when the game starts isn't a move: hidden from the first picture
        cursor_x_ = x;
        cursor_y_ = y;
        SDL_ShowCursor(SDL_DISABLE);
    } else if (x != cursor_x_ || y != cursor_y_) {
        cursor_x_ = x;
        cursor_y_ = y;
        cursor_moved_ms_ = now;
        SDL_ShowCursor(SDL_ENABLE);
    } else if (now - cursor_moved_ms_ > kCursorIdleMs) {
        SDL_ShowCursor(SDL_DISABLE);
    }
}

}  // namespace presentation
