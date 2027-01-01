// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "presentation/colour_walk.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <vector>

#include "presentation/colour_look.hpp"
#include "presentation/enhance/parallel_rows.hpp"

namespace presentation {

void walk_colours(const Picture& from, const Picture& to, int by, Picture& out) {
    out.width = to.width;
    out.height = to.height;
    out.rgba.resize(to.rgba.size());
    if (from.rgba.size() != to.rgba.size()) {
        out.rgba = to.rgba;
        return;
    }
    const std::size_t row = static_cast<std::size_t>(to.width) * 4;
    enhance::parallel_rows(to.height, [&](int first, int end) {
        const std::size_t last = static_cast<std::size_t>(end) * row;
        for (std::size_t i = static_cast<std::size_t>(first) * row; i < last; ++i) out.rgba[i] = walked(from.rgba[i], to.rgba[i], by);
    });
}

namespace {


// What a pixel of an upscaled picture is made of: one of the palette's colours, or two with so much (of 256) of the second, as a
// scaler blends neighbours. The pair and share that come nearest it; the answers kept by colour, as a picture has few.
class Mix {
public:
    struct Of {
        std::uint8_t first = 0;
        std::uint8_t second = 0;
        int share = 0;
    };

    explicit Mix(const std::vector<std::uint8_t>& palette) : colours_(palette.size() / 3) {
        for (std::size_t i = 0; i + 2 < palette.size(); i += 3) {
            const std::array<std::uint8_t, 3> rgb = look_rgb(palette[i], palette[i + 1], palette[i + 2]);
            rgb_.insert(rgb_.end(), rgb.begin(), rgb.end());
        }
    }

    const Of& of(const std::uint8_t* pixel) {
        const std::uint32_t colour = static_cast<std::uint32_t>(pixel[0]) << 16 | static_cast<std::uint32_t>(pixel[1]) << 8 | pixel[2];
        Slot& slot = kept_[(colour * 2654435761U) >> (32 - kSlotBits)];
        if (slot.colour != colour) {
            slot.colour = colour;
            slot.of = found(pixel);
        }
        return slot.of;
    }

private:
    static constexpr int kSlotBits = 10;
    static constexpr int kWhole = 256;
    struct Slot {
        std::uint32_t colour = 0xffffffff;
        Of of;
    };

    Of found(const std::uint8_t* pixel) const {
        Of best;
        long least = -1;
        for (std::size_t a = 0; a < colours_; ++a) {
            for (std::size_t b = a; b < colours_; ++b) {
                long along = 0;
                long length = 0;
                for (std::size_t i = 0; i < 3; ++i) {
                    const long span = rgb_[b * 3 + i] - rgb_[a * 3 + i];
                    along += (pixel[i] - rgb_[a * 3 + i]) * span;
                    length += span * span;
                }
                const int share = length == 0 ? 0 : static_cast<int>(std::clamp(along * kWhole / length, 0L, static_cast<long>(kWhole)));
                long apart = 0;
                for (std::size_t i = 0; i < 3; ++i) {
                    const long d = pixel[i] - (rgb_[a * 3 + i] + (rgb_[b * 3 + i] - rgb_[a * 3 + i]) * share / kWhole);
                    apart += d * d;
                }
                if (least < 0 || apart < least) {
                    least = apart;
                    best = {static_cast<std::uint8_t>(a), static_cast<std::uint8_t>(b), share};
                }
            }
        }
        return best;
    }

    std::size_t colours_;
    std::vector<int> rgb_;
    std::array<Slot, 1U << kSlotBits> kept_{};
};

}  // namespace

void walk_by_palette(const Picture& picture, const std::vector<std::uint8_t>& from, const std::vector<std::uint8_t>& to, int by, Picture& out) {
    out.width = picture.width;
    out.height = picture.height;
    out.rgba.resize(picture.rgba.size());
    if (from.size() < 3 || to.size() != from.size()) {
        out.rgba = picture.rgba;
        return;
    }
    const std::size_t row = static_cast<std::size_t>(picture.width) * 4;
    std::vector<std::array<std::uint8_t, 3>> looked(to.size() / 3);  // each colour in the look once, not twice a pixel
    for (std::size_t i = 0; i < looked.size(); ++i) looked[i] = look_rgb(to[i * 3], to[i * 3 + 1], to[i * 3 + 2]);
    enhance::parallel_rows(picture.height, [&](int first, int end) {
        constexpr int kWhole = 256;
        Mix mix(from);
        const std::size_t last = static_cast<std::size_t>(end) * row;
        for (std::size_t i = static_cast<std::size_t>(first) * row; i < last; i += 4) {
            const Mix::Of& of = mix.of(&picture.rgba[i]);
            const std::array<std::uint8_t, 3>& first = looked[of.first];
            const std::array<std::uint8_t, 3>& second = looked[of.second];
            for (std::size_t c = 0; c < 3; ++c) {
                const int one = first[c];
                const int other = second[c];
                out.rgba[i + c] = walked(picture.rgba[i + c], static_cast<std::uint8_t>(one + (other - one) * of.share / kWhole), by);
            }
            out.rgba[i + 3] = picture.rgba[i + 3];
        }
    });
}

}  // namespace presentation
