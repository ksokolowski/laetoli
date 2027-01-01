// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "presentation/recolour.hpp"

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdlib>
#include <cstring>

#include "presentation/colour_look.hpp"
#include "presentation/enhance/parallel_rows.hpp"

namespace presentation {

int mix_share(long along, long length) {
    // Outside 1 .. length - 1 the clamp decides. Inside, the divide is a double's, which every armhf core has, not the integer
    // divide the A12's build makes a library call: exact, as both are below 2^26 and the quotient below 256, so it's at least
    // 1 / length from the next whole number, far more than a double's rounding.
    if (length <= 0 || along <= 0) return 0;
    if (along >= length) return 255;
    return static_cast<int>(static_cast<double>(along * 256) / static_cast<double>(length));
}

namespace {

constexpr int kEntries = 256;
constexpr int kWhole = 256;
constexpr std::size_t kSmallPalette = 16;  // a page of 16 colours uses its indices' low four bits, as picture_of does

using Table = std::array<std::array<int, 3>, kEntries>;

Table table_of(const std::vector<std::uint8_t>& palette) {
    Table t{};
    for (std::size_t e = 0; e < t.size() && e * 3 + 2 < palette.size(); ++e) {
        const std::array<std::uint8_t, 3> rgb = look_rgb(palette[e * 3], palette[e * 3 + 1], palette[e * 3 + 2]);
        t[e] = {rgb[0], rgb[1], rgb[2]};
    }
    return t;
}

std::uint8_t mask_of(const std::vector<std::uint8_t>& palette) { return palette.size() / 3 > kSmallPalette ? 0xff : 0xf; }

// The colours a shown pixel can be made of: the game pixel it came from and its eight neighbours, each once, its own first.
struct Candidates {
    std::array<std::uint8_t, 9> entry{};
    int count = 0;
};

// The pair of `near` and the share of the second that come nearest `pixel`: its own colour alone where it is that.
template <typename Pair>
Pair nearest(const std::uint8_t* pixel, const Candidates& near, const Table& rgb) {
    const std::array<int, 3>& own = rgb[near.entry[0]];
    if (pixel[0] == own[0] && pixel[1] == own[1] && pixel[2] == own[2]) return {near.entry[0], near.entry[0], 0};
    Pair best{near.entry[0], near.entry[0], 0};
    long least = -1;
    for (int a = 0; a < near.count; ++a) {
        for (int b = a; b < near.count; ++b) {
            const std::array<int, 3>& ca = rgb[near.entry[static_cast<std::size_t>(a)]];
            const std::array<int, 3>& cb = rgb[near.entry[static_cast<std::size_t>(b)]];
            long along = 0;
            long length = 0;
            for (std::size_t i = 0; i < 3; ++i) {
                along += static_cast<long>(pixel[i] - ca[i]) * (cb[i] - ca[i]);
                length += static_cast<long>(cb[i] - ca[i]) * (cb[i] - ca[i]);
            }
            const int share = mix_share(along, length);
            long apart = 0;
            for (std::size_t i = 0; i < 3; ++i) {
                const long d = pixel[i] - (ca[i] + (cb[i] - ca[i]) * share / kWhole);
                apart += d * d;
            }
            if (least < 0 || apart < least) {
                least = apart;
                best = {near.entry[static_cast<std::size_t>(a)], near.entry[static_cast<std::size_t>(b)], static_cast<std::uint8_t>(share)};
            }
        }
    }
    return best;
}

// The game pixel at `gx`, `gy` and its eight neighbours, the edges held, each entry once.
Candidates candidates_at(const std::uint8_t* pixels, int width, int height, std::uint8_t mask, int gx, int gy) {
    const auto entry = [&](int x, int y) { return static_cast<std::uint8_t>(pixels[static_cast<std::size_t>(std::clamp(y, 0, height - 1)) * static_cast<std::size_t>(width) + static_cast<std::size_t>(std::clamp(x, 0, width - 1))] & mask); };
    Candidates near;
    near.entry[0] = entry(gx, gy);
    near.count = 1;
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dx = -1; dx <= 1; ++dx) {
            const std::uint8_t e = entry(gx + dx, gy + dy);
            bool seen = false;  // a loop, not std::find: the A12's build makes that a memchr call
            for (int k = 0; k < near.count; ++k) seen = seen || near.entry[static_cast<std::size_t>(k)] == e;
            if (!seen) near.entry[static_cast<std::size_t>(near.count++)] = e;
        }
    }
    return near;
}

}  // namespace

void Recolouring::make(const Picture& upscaled, const std::uint8_t* pixels, int width, int height, const std::vector<std::uint8_t>& palette) {
    drawn_into_ = nullptr;
    width_ = upscaled.width;
    height_ = upscaled.height;
    of_.assign(static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_), Of{0, 0, 0});
    const Table rgb = table_of(palette);
    const std::uint8_t mask = mask_of(palette);
    const int scale = width > 0 ? std::max(1, width_ / width) : 1;
    // Each shown column's and row's game pixel, so no pixel divides.
    std::vector<int> column(static_cast<std::size_t>(width_));
    std::vector<int> row(static_cast<std::size_t>(height_));
    for (int x = 0; x < width_; ++x) column[static_cast<std::size_t>(x)] = std::min(x / scale, width - 1);
    for (int y = 0; y < height_; ++y) row[static_cast<std::size_t>(y)] = std::min(y / scale, height - 1);
    enhance::parallel_rows(height_, [&](int first, int end) {
        for (int y = first; y < end; ++y) {
            const int gy = row[static_cast<std::size_t>(y)];
            for (int x = 0; x < width_; ++x) {
                const int gx = column[static_cast<std::size_t>(x)];
                const std::size_t i = static_cast<std::size_t>(y) * static_cast<std::size_t>(width_) + static_cast<std::size_t>(x);
                const std::uint8_t* pixel = &upscaled.rgba[i * 4];
                // Most are their own game pixel's colour: no neighbours looked at.
                const auto own = static_cast<std::uint8_t>(pixels[static_cast<std::size_t>(gy) * static_cast<std::size_t>(width) + static_cast<std::size_t>(gx)] & mask);
                if (pixel[0] == rgb[own][0] && pixel[1] == rgb[own][1] && pixel[2] == rgb[own][2]) {
                    of_[i] = Of{own, own, 0};
                    continue;
                }
                of_[i] = nearest<Of>(pixel, candidates_at(pixels, width, height, mask, gx, gy), rgb);
            }
        }
    });
    list_mixes();
    find_used(pixels, static_cast<std::size_t>(width) * static_cast<std::size_t>(height), mask, rgb);
}

// A fade's picture is a few thousand mixes of its colours: each pixel's number in their list, so a drawing works each out once and
// a pixel is one look-up. Left as it is if they're more than a 16-bit number holds.
void Recolouring::list_mixes() {
    constexpr std::size_t kSlotBits = 17;
    constexpr std::size_t kSlots = std::size_t{1} << kSlotBits;
    constexpr std::size_t kMost = std::size_t{1} << 16;
    struct Slot {
        std::uint32_t key = 0;
        std::uint16_t mix = 0;
    };
    std::vector<Slot> slots(kSlots);
    mixes_.clear();
    index_.resize(of_.size());
    for (std::size_t i = 0; i < of_.size(); ++i) {
        const Of& of = of_[i];
        const std::uint32_t key = 1U << 24 | of.first | static_cast<std::uint32_t>(of.second) << 8 | static_cast<std::uint32_t>(of.share) << 16;
        std::size_t s = (key * 2654435761U) >> (32 - kSlotBits);
        while (slots[s].key != 0 && slots[s].key != key) s = (s + 1) & (kSlots - 1);
        if (slots[s].key == 0) {
            if (mixes_.size() == kMost) {
                mixes_.clear();
                index_.clear();
                return;
            }
            slots[s] = {key, static_cast<std::uint16_t>(mixes_.size())};
            mixes_.push_back(of);
        }
        index_[i] = slots[s].mix;
    }
    of_.clear();
    of_.shrink_to_fit();
}

// The entries the page uses, and which share a colour in the palette made in.
void Recolouring::find_used(const std::uint8_t* pixels, std::size_t count, std::uint8_t mask, const std::array<std::array<int, 3>, 256>& rgb) {
    std::array<bool, kEntries> in_use{};
    for (std::size_t i = 0; i < count; ++i) in_use[pixels[i] & mask] = true;
    used_.clear();
    leader_.clear();
    for (int e = 0; e < kEntries; ++e) {
        if (!in_use[static_cast<std::size_t>(e)]) continue;
        std::uint8_t lead = static_cast<std::uint8_t>(e);
        for (const std::uint8_t u : used_) {
            if (rgb[u] == rgb[static_cast<std::size_t>(e)]) {
                lead = u;
                break;
            }
        }
        used_.push_back(static_cast<std::uint8_t>(e));
        leader_.push_back(lead);
    }
}

bool Recolouring::keeps_apart(const std::vector<std::uint8_t>& palette) const {
    // A fade moves 32 entries a retrace, so two of one colour whole can be a pass apart in a step: 2 a pass in, 4 out (cs:91cf,
    // cs:9286). That much is a frame's shade off where a blend took the other; more is two colours the pixels can't tell apart.
    constexpr int kPass = 4;
    for (std::size_t i = 0; i < used_.size(); ++i) {
        const std::size_t e = std::size_t{used_[i]} * 3;
        const std::size_t l = std::size_t{leader_[i]} * 3;
        if (e + 2 >= palette.size() || l + 2 >= palette.size()) return false;
        for (std::size_t c = 0; c < 3; ++c) {
            if (std::abs(palette[e + c] - palette[l + c]) > kPass) return false;
        }
    }
    return true;
}

namespace {

std::uint8_t blend(int a, int b, int share) { return static_cast<std::uint8_t>((a * (kWhole - share) + b * share + kWhole / 2) / kWhole); }

}  // namespace

// Each mix's colour in `rgb`, a word a pixel.
std::vector<std::uint32_t> Recolouring::mix_colours(const std::array<std::array<int, 3>, 256>& rgb) const {
    std::vector<std::uint32_t> colour(mixes_.size());
    for (std::size_t m = 0; m < mixes_.size(); ++m) {
        const Of& of = mixes_[m];
        const std::array<std::uint8_t, 4> bytes{blend(rgb[of.first][0], rgb[of.second][0], of.share), blend(rgb[of.first][1], rgb[of.second][1], of.share),
                                                blend(rgb[of.first][2], rgb[of.second][2], of.share), 0xff};
        std::memcpy(&colour[m], bytes.data(), sizeof(std::uint32_t));
    }
    return colour;
}

// The pixels whose mix's colour moved, into `out`, which holds the last drawing: a fade moves 32 entries a retrace, and most of a
// picture keeps its colour (an eighth of the pixels changed a step on the intro, in bands of rows). The rows written into `changed`.
void Recolouring::draw_moved(const std::vector<std::uint32_t>& colour, Picture& out, PictureRows* changed) const {
    std::vector<std::uint8_t> moved(colour.size());
    bool any = false;
    for (std::size_t m = 0; m < colour.size(); ++m) {
        moved[m] = colour[m] != drawn_colour_[m] ? 1 : 0;
        any = any || moved[m] != 0;
    }
    if (!any) return;
    std::vector<std::uint8_t> row_moved(static_cast<std::size_t>(height_), 0);
    enhance::parallel_rows(height_, [&](int first, int end) {
        for (int y = first; y < end; ++y) {
            const std::size_t row = static_cast<std::size_t>(y) * static_cast<std::size_t>(width_);
            std::uint8_t wrote = 0;
            for (std::size_t i = row; i < row + static_cast<std::size_t>(width_); ++i) {
                if (moved[index_[i]] == 0) continue;
                std::memcpy(&out.rgba[i * 4], &colour[index_[i]], sizeof(std::uint32_t));
                wrote = 1;
            }
            row_moved[static_cast<std::size_t>(y)] = wrote;
        }
    });
    if (changed == nullptr) return;
    for (int y = 0; y < height_; ++y) {
        if (row_moved[static_cast<std::size_t>(y)] != 0) changed->include(y, y + 1);
    }
}

void Recolouring::draw(const std::vector<std::uint8_t>& palette, Picture& out, PictureRows* changed) {
    const Table rgb = table_of(palette);
    const std::size_t size = static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_) * 4;
    if (!index_.empty()) {
        std::vector<std::uint32_t> colour = mix_colours(rgb);
        if (drawn_into_ == &out && out.width == width_ && out.height == height_ && out.rgba.size() == size && drawn_colour_.size() == colour.size()) {
            draw_moved(colour, out, changed);
        } else {
            out.width = width_;
            out.height = height_;
            out.rgba.resize(size);
            enhance::parallel_rows(height_, [&](int first, int end) {
                const std::size_t last = static_cast<std::size_t>(end) * static_cast<std::size_t>(width_);
                for (std::size_t i = static_cast<std::size_t>(first) * static_cast<std::size_t>(width_); i < last; ++i) std::memcpy(&out.rgba[i * 4], &colour[index_[i]], sizeof(std::uint32_t));
            });
            if (changed != nullptr) changed->include(0, height_);
        }
        drawn_colour_ = std::move(colour);
        drawn_into_ = &out;
        return;
    }
    out.width = width_;
    out.height = height_;
    out.rgba.resize(size);
    enhance::parallel_rows(height_, [&](int first, int end) {
        const std::size_t last = static_cast<std::size_t>(end) * static_cast<std::size_t>(width_);
        for (std::size_t i = static_cast<std::size_t>(first) * static_cast<std::size_t>(width_); i < last; ++i) {
            const Of& of = of_[i];
            const std::array<int, 3>& a = rgb[of.first];
            const std::array<int, 3>& b = rgb[of.second];
            std::uint8_t* p = &out.rgba[i * 4];
            for (std::size_t c = 0; c < 3; ++c) p[c] = blend(a[c], b[c], of.share);
            p[3] = 0xff;
        }
    });
    if (changed != nullptr) changed->include(0, height_);
    drawn_into_ = nullptr;
}

}  // namespace presentation
