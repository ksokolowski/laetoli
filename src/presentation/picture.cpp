// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "presentation/picture.hpp"

#include <algorithm>
#include <array>
#include <cstdlib>
#include <utility>

#include "core/same_bytes.hpp"
#include "presentation/enhance/upscale.hpp"
#include "presentation/recolour.hpp"

namespace presentation {
namespace {

constexpr std::size_t kLevelColours = 16;

int scale_for(const PictureStyle& style) { return std::clamp(style.scale, 2, enhance::max_hd_scale(style.profile)); }

}  // namespace

PictureStyle picture_style(const std::map<std::string, std::string>& settings) {
    PictureStyle style;
    const auto setting = [&](const char* name) {
        const auto found = settings.find(name);
        return found != settings.end() ? found->second : std::string();
    };
    style.enhanced = setting("enhanced") == "true";
    if (enhance::is_supported_hd_profile(setting("hd_profile"))) style.profile = setting("hd_profile");
    const long scale = std::strtol(setting("render_scale").c_str(), nullptr, 10);
    if (scale >= 2 && scale <= enhance::kMaxHdScale) style.scale = static_cast<int>(scale);
    style.smooth = setting("smooth_motion") != "false";
    const std::string aspect = setting("aspect");
    style.wide = aspect == "widescreen";
    style.shape = aspect == "4:3" ? Shape::FourThree : aspect == "stretch" ? Shape::Stretch : Shape::Keep;
    style.spawn_by_picture = setting("spawn_view") == "picture";
    const std::string dither = setting("dither_smoothing");
    style.look.dither = dither == "off" ? 0 : dither == "smoother" ? 2 : 1;  // each on unless set otherwise
    style.look.full_range = setting("colour_range") != "game";
    style.look.vivid = setting("colours") != "drawn";
    style.look.sky_gradient = setting("sky") != "drawn";
    if (!setting("backdrop_fill").empty()) style.backdrop_fill = setting("backdrop_fill");
    return style;
}

PictureStyle use_picture_style(const std::map<std::string, std::string>& settings) {
    PictureStyle style = picture_style(settings);
    set_colour_look(style.enhanced ? style.look : ColourLook{});
    return style;
}

Picture picture_of(const std::uint8_t* pixels, int width, int height, const std::vector<std::uint8_t>& palette) {
    Picture picture{width, height, std::vector<std::uint8_t>(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4)};
    const std::uint8_t mask = palette.size() / 3 > kLevelColours ? 0xff : 0xf;
    std::array<std::array<std::uint8_t, 3>, 256> rgb{};  // each colour once, in the look
    for (std::size_t colour = 0; colour < rgb.size() && colour * 3 + 2 < palette.size(); ++colour) rgb[colour] = look_rgb(palette[colour * 3], palette[colour * 3 + 1], palette[colour * 3 + 2]);
    for (std::size_t i = 0; i < static_cast<std::size_t>(width) * static_cast<std::size_t>(height); ++i) {
        const std::array<std::uint8_t, 3>& c = rgb[pixels[i] & mask];
        std::copy(c.begin(), c.end(), picture.rgba.begin() + static_cast<std::ptrdiff_t>(i * 4));
        picture.rgba[i * 4 + 3] = 0xff;
    }
    return picture;
}

Picture styled(Picture picture, const PictureStyle& style) {
    if (!style.enhanced) return picture;
    const int scale = scale_for(style);
    smooth_dither(picture.rgba, picture.width, picture.height, colour_look().dither);
    picture.rgba = enhance::upscale_rgba(picture.rgba, picture.width, picture.height, scale, style.profile);
    picture.width *= scale;
    picture.height *= scale;
    return picture;
}

const Picture& StyledCache::styled(const std::uint8_t* pixels, int width, int height, const std::vector<std::uint8_t>& palette, const PictureStyle& style,
                                   const std::vector<std::uint8_t>* whole) {
    const auto count = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    const bool same = picture_.width != 0 && style == style_ && palette == palette_ && pixels_.size() == count && core::same_bytes(pixels_.data(), pixels, count);
    if (same) return picture_;
    if (whole != nullptr && style.enhanced && whole->size() == palette.size()) {
        if (const Picture* recoloured_page = recoloured(pixels, width, height, palette, style, *whole)) return *recoloured_page;
    }
    pixels_.assign(pixels, pixels + count);
    palette_ = palette;
    // Indices and palette can change with no colour changing (unused entries, bits a small palette leaves out): the intro's fades
    // write the palette every step, and upscaling a page again is 20 ms on the A12.
    Picture source = picture_of(pixels, width, height, palette);
    if (picture_.width != 0 && style == style_ && source.width == source_.width && core::same_bytes(source.rgba, source_.rgba)) return picture_;
    source_ = source;
    style_ = style;
    picture_ = presentation::styled(std::move(source), style);
    changed_whole();
    return picture_;
}

// The page in a fade's step: upscaled once in colours the fade passes through, the whole ones first, and drawn again in each step's.
// A step that brings two of those colours apart (cs:90de takes two of one colour to two) is upscaled itself, and drawn from after.
const Picture* StyledCache::recoloured(const std::uint8_t* pixels, int width, int height, const std::vector<std::uint8_t>& palette, const PictureStyle& style,
                                       const std::vector<std::uint8_t>& whole) {
    const auto count = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    const bool same_fade = recolouring_ != nullptr && whole_style_ == style && whole_palette_ == whole && whole_pixels_.size() == count &&
                           core::same_bytes(whole_pixels_.data(), pixels, count);
    const auto make = [&](const std::vector<std::uint8_t>& in) {
        made_in_ = in;
        whole_picture_ = presentation::styled(picture_of(pixels, width, height, in), style);
        if (recolouring_ == nullptr) recolouring_ = std::make_shared<Recolouring>();
        recolouring_->make(whole_picture_, pixels, width, height, in);
    };
    if (!same_fade) {
        whole_pixels_.assign(pixels, pixels + count);
        whole_palette_ = whole;
        whole_style_ = style;
        make(whole);
    }
    if (!recolouring_->keeps_apart(palette)) make(palette);
    pixels_.assign(pixels, pixels + count);
    palette_ = palette;
    style_ = style;
    source_ = Picture{};  // what's drawn isn't an upscale of these colours: the next page without a fade is upscaled
    if (palette == made_in_) {
        picture_ = whole_picture_;
        changed_whole();
    } else {
        PictureRows rows;
        recolouring_->draw(palette, picture_, &rows);
        if (!rows.empty()) changed(rows);
    }
    return &picture_;
}

// The picture made again some other way than a fade's drawing: all of it changed, and what a fade drew gone from it.
void StyledCache::changed_whole() {
    if (recolouring_ != nullptr) recolouring_->forget_drawn();
    changed({0, picture_.height});
}

void StyledCache::changed(const PictureRows& rows) {
    changed_.include(rows.top, rows.bottom);
    ++version_;
    history_[version_ % kKept] = rows;
}

PictureRows StyledCache::changed_since(std::uint64_t version) const {
    if (version == 0 || version > version_ || version_ - version > kKept) return {0, picture_.height};
    PictureRows rows;
    for (std::uint64_t v = version + 1; v <= version_; ++v) rows.include(history_[v % kKept].top, history_[v % kKept].bottom);
    return rows;
}

std::vector<PictureRect> changed_rects(const PictureChange& change, int width, int height) {
    std::vector<PictureRect> rects;
    const auto add = [&](int x, int y, int w, int h) {
        if (w > 0 && h > 0) rects.push_back({x, y, w, h});
    };
    const int top = std::clamp(change.rows.top, 0, height);
    add(0, top, width, std::clamp(change.rows.bottom, top, height) - top);
    const int down = std::min(change.down, height / 2);
    add(0, 0, width, down);
    add(0, height - down, width, down);
    const int across = std::min(change.across, width / 2);
    add(0, down, across, height - 2 * down);
    add(width - across, down, across, height - 2 * down);
    return rects;
}

int style_scale(const PictureStyle& style) { return scale_for(style); }

std::string style_runs(const PictureStyle& style) { return style.enhanced ? enhance::describe_hd_scaler(style.profile, scale_for(style)) : "nothing"; }

}  // namespace presentation
