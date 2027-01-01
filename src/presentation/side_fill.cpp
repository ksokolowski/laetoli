// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "presentation/side_fill.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstring>

#include "core/same_bytes.hpp"
#include "presentation/enhance/parallel_rows.hpp"

namespace presentation {
namespace {

constexpr int kBlurRadius = 2;  // three box passes of 5 cover pixels: close to a gaussian of 2.4, 10 game pixels
constexpr int kBlurPasses = 3;
constexpr int kTaps = 2 * kBlurRadius + 1;
constexpr int kDarkPercent = 60;
constexpr int kTop = 255;

std::size_t at(int x, int y, int width) { return (static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)) * 4; }

// One box pass along rows (`across`) or columns, the edges held, as a running sum over a line padded with its edges' values. The
// cover is small, so on one core.
void box_pass(std::vector<int>& px, int width, int height, bool across, std::vector<int>& line) {
    const int lines = across ? height : width;
    const int length = across ? width : height;
    const std::size_t step = across ? 3 : static_cast<std::size_t>(width) * 3;
    line.resize(static_cast<std::size_t>(length + 2 * kBlurRadius + 1) * 3);
    for (int l = 0; l < lines; ++l) {
        int* first = px.data() + (across ? static_cast<std::size_t>(l) * static_cast<std::size_t>(width) * 3 : static_cast<std::size_t>(l) * 3);
        for (int i = 0; i < length; ++i) std::copy_n(first + static_cast<std::size_t>(i) * step, 3, line.data() + static_cast<std::size_t>(i + kBlurRadius) * 3);
        for (int i = 0; i < kBlurRadius; ++i) std::copy_n(line.data() + static_cast<std::size_t>(kBlurRadius) * 3, 3, line.data() + static_cast<std::size_t>(i) * 3);
        for (int i = length + kBlurRadius; i <= length + 2 * kBlurRadius; ++i) {
            std::copy_n(line.data() + static_cast<std::size_t>(length + kBlurRadius - 1) * 3, 3, line.data() + static_cast<std::size_t>(i) * 3);
        }
        std::array<int, 3> sum{};
        for (std::size_t k = 0; k < static_cast<std::size_t>(kTaps) * 3; ++k) sum[k % 3] += line[k];
        for (std::size_t i = 0; i < static_cast<std::size_t>(length); ++i) {
            for (std::size_t c = 0; c < 3; ++c) {
                first[i * step + c] = sum[c] / kTaps;
                sum[c] += line[(i + kTaps) * 3 + c] - line[i * 3 + c];
            }
        }
    }
}

using Colour = std::array<std::uint8_t, 4>;

// The edge's colour if the column (`down`) or row at `at_` is one colour throughout.
bool one_colour(const Picture& game, int at_, bool down, Colour& colour) {
    const int length = down ? game.height : game.width;
    const auto pixel = [&](int i) { return game.rgba.data() + (down ? at(at_, i, game.width) : at(i, at_, game.width)); };
    std::memcpy(colour.data(), pixel(0), 4);
    for (int i = 1; i < length; ++i) {
        if (std::memcmp(colour.data(), pixel(i), 4) != 0) return false;
    }
    return true;
}

// What goes round the picture: left, right, above, below, each a plain colour or the blurred cover.
struct Edges {
    std::array<Colour, 4> colour{};
    std::array<bool, 4> plain{};
};

Edges edges_of(const Picture& game) {
    Edges e;
    e.plain[0] = one_colour(game, 0, true, e.colour[0]);
    e.plain[1] = one_colour(game, game.width - 1, true, e.colour[1]);
    if (e.plain[0] && e.plain[1] && e.colour[0] == e.colour[1]) {
        // Both sides the same colour: the picture is on that background, above and below too.
        e.plain = {true, true, true, true};
        e.colour = {e.colour[0], e.colour[0], e.colour[0], e.colour[0]};
        return e;
    }
    e.plain[2] = one_colour(game, 0, false, e.colour[2]);
    e.plain[3] = one_colour(game, game.height - 1, false, e.colour[3]);
    return e;
}

// Where shown pixels' centres fall in the cover along one axis: the cover pixel before, the one after, and the after's share of 256.
struct Between {
    int before;
    int after;
    int share;
};

std::vector<Between> between(int count, double offset, int scale, int cover_size) {
    constexpr int kOf = 256;
    std::vector<Between> b(static_cast<std::size_t>(std::max(count, 0)));
    for (int i = 0; i < count; ++i) {
        // The centre in game pixels of the cover, then in its own.
        const double g = std::clamp((i + offset + 0.5) / scale / kCoverStep - 0.5, 0.0, cover_size - 1.0);
        const auto before = static_cast<int>(g);
        b[static_cast<std::size_t>(i)] = {before, std::min(before + 1, cover_size - 1), static_cast<int>(std::lround((g - before) * kOf))};
    }
    return b;
}

constexpr int kWhole = 256;

// Each of the cover's rows across the result's width, between its columns: a channel's top or bottom in the blend between rows,
// at most 255 by 256. Worked out once a fill, so a row of the result is two of these blended, the same sums as four pixels each.
// Only the result's columns in `spans`, into `rows`, the rest left as they were.
void across_rows(const Picture& cover, const std::vector<Between>& columns, const std::vector<ColumnSpan>& spans, std::vector<std::uint16_t>& rows) {
    const std::size_t width = columns.size();
    rows.resize(static_cast<std::size_t>(cover.height) * width * 4);
    for (int cy = 0; cy < cover.height; ++cy) {
        std::uint16_t* row = rows.data() + static_cast<std::size_t>(cy) * width * 4;
        for (const ColumnSpan& span : spans) {
            for (auto x = static_cast<std::size_t>(span.first); x < static_cast<std::size_t>(span.end); ++x) {
                const Between& b = columns[x];
                const std::uint8_t* left = cover.rgba.data() + at(b.before, cy, cover.width);
                const std::uint8_t* right = cover.rgba.data() + at(b.after, cy, cover.width);
                for (std::size_t c = 0; c < 4; ++c) row[x * 4 + c] = static_cast<std::uint16_t>(left[c] * (kWhole - b.share) + right[c] * b.share);
            }
        }
    }
}

// Pixels `first` to `end` of a row of the result, from two rows of across_rows: one blend a channel, a run of them in order.
void sample_run(const std::uint16_t* top, const std::uint16_t* bottom, int share, std::uint8_t* out, int first, int end) {
    constexpr int kHalf = 1 << 15, kShift = 16;
    const auto keep = static_cast<std::uint32_t>(kWhole - share);
    const auto take = static_cast<std::uint32_t>(share);
    for (std::size_t i = static_cast<std::size_t>(first) * 4; i < static_cast<std::size_t>(end) * 4; ++i) out[i] = static_cast<std::uint8_t>((top[i] * keep + bottom[i] * take + kHalf) >> kShift);
}

}  // namespace

namespace {

// `game` enlarged to cover `width` by `height` game pixels, centred, each of the cover's pixels the mean of the `kCoverStep` by
// `kCoverStep` under it: three ints a pixel, to be blurred.
// Each of `count` cover columns' (or rows') `kCoverStep` game pixels, `size` shown game pixels enlarged by `enlarge` from `offset`.
std::vector<int> sources(int count, int size, double offset, double enlarge, int last) {
    std::vector<int> s(static_cast<std::size_t>(count) * kCoverStep);
    for (std::size_t i = 0; i < s.size(); ++i) s[i] = std::clamp(static_cast<int>((std::min(static_cast<int>(i), size - 1) + offset + 0.5) / enlarge), 0, last);
    return s;
}

// The `kCoverStep` by `kCoverStep` game pixels under cover pixel `cx`, `cy`, summed.
std::array<int, 3> summed(const Picture& game, const std::vector<int>& source_x, const std::vector<int>& source_y, int cx, int cy) {
    std::array<int, 3> sum{};
    for (int dy = 0; dy < kCoverStep; ++dy) {
        const int sy = source_y[static_cast<std::size_t>(cy) * kCoverStep + static_cast<std::size_t>(dy)];
        for (int dx = 0; dx < kCoverStep; ++dx) {
            const std::uint8_t* p = game.rgba.data() + at(source_x[static_cast<std::size_t>(cx) * kCoverStep + static_cast<std::size_t>(dx)], sy, game.width);
            for (std::size_t c = 0; c < 3; ++c) sum[c] += p[c];
        }
    }
    return sum;
}

// Cover columns `first` to `end`, `end - first` across.
std::vector<int> averaged(const Picture& game, int width, int height, const Picture& cover, int first, int end) {
    const double enlarge = std::max({1.0, static_cast<double>(width) / game.width, static_cast<double>(height) / game.height});
    // The game pixels each cover column and row takes, worked out once, not twice a sample.
    const std::vector<int> source_x = sources(cover.width, width, (game.width * enlarge - width) / 2, enlarge, game.width - 1);
    const std::vector<int> source_y = sources(cover.height, height, (game.height * enlarge - height) / 2, enlarge, game.height - 1);
    const auto across = static_cast<std::size_t>(end - first);
    std::vector<int> px(across * static_cast<std::size_t>(cover.height) * 3);
    for (int cy = 0; cy < cover.height; ++cy) {
        for (int cx = first; cx < end; ++cx) {
            const std::array<int, 3> sum = summed(game, source_x, source_y, cx, cy);
            for (std::size_t c = 0; c < 3; ++c) px[(static_cast<std::size_t>(cy) * across + static_cast<std::size_t>(cx - first)) * 3 + c] = sum[c] / (kCoverStep * kCoverStep);
        }
    }
    return px;
}

}  // namespace

namespace {

// Cover columns `part` blurred and darkened into `cover`. Made from as many more either side as the blur reaches, the most a column
// takes from: the same as from the whole cover.
void blurred_part(const Picture& game, int width, int height, Picture& cover, ColumnSpan part, std::vector<int>& line) {
    constexpr int kReach = kBlurRadius * kBlurPasses;
    const int first = std::max(part.first - kReach, 0);
    const int end = std::min(part.end + kReach, cover.width);
    const int across = end - first;
    std::vector<int> px = averaged(game, width, height, cover, first, end);
    for (int pass = 0; pass < kBlurPasses; ++pass) {
        box_pass(px, across, cover.height, true, line);
        box_pass(px, across, cover.height, false, line);
    }
    for (int cy = 0; cy < cover.height; ++cy) {
        for (int cx = part.first; cx < part.end; ++cx) {
            const int* from = px.data() + (static_cast<std::size_t>(cy) * static_cast<std::size_t>(across) + static_cast<std::size_t>(cx - first)) * 3;
            std::uint8_t* to = cover.rgba.data() + at(cx, cy, cover.width);
            for (std::size_t c = 0; c < 3; ++c) to[c] = static_cast<std::uint8_t>(std::min(from[c], kTop) * kDarkPercent / 100);
            to[3] = 0xff;
        }
    }
}

}  // namespace

Picture blurred_cover(const Picture& game, int width, int height) {
    const int across = (width + kCoverStep - 1) / kCoverStep;
    return blurred_cover(game, width, height, {{0, across}});
}

Picture blurred_cover(const Picture& game, int width, int height, const std::vector<ColumnSpan>& columns) {
    Picture cover;
    cover.width = (width + kCoverStep - 1) / kCoverStep;
    cover.height = (height + kCoverStep - 1) / kCoverStep;
    if (game.width == 0 || game.height == 0 || width == 0 || height == 0) return cover;
    cover.rgba.assign(static_cast<std::size_t>(cover.width) * static_cast<std::size_t>(cover.height) * 4, 0);
    std::vector<int> line;
    for (const ColumnSpan& part : columns) {
        if (part.first < part.end) blurred_part(game, width, height, cover, {std::max(part.first, 0), std::min(part.end, cover.width)}, line);
    }
    return cover;
}

namespace {

// Where the picture sits in the result, where each row of the result falls in the cover, and the cover's rows across it.
struct Layout {
    int width;
    int left;
    int top;
    std::vector<Between> rows;
    const std::vector<std::uint16_t>* across;
};

// Pixels `first` to `end` of row `y` of the result, round the picture on side `e`: its edge's colour or the cover.
void fill_run(Picture& out, const Edges& edges, const Layout& at_, int y, std::size_t e, int first, int end) {
    if (first >= end) return;  // the picture reaches this side: with none to fill, there's no cover to look in
    std::uint8_t* row = out.rgba.data() + at(0, y, at_.width);
    if (edges.plain[e]) {
        for (int x = first; x < end; ++x) std::memcpy(row + static_cast<std::size_t>(x) * 4, edges.colour[e].data(), 4);
        return;
    }
    const Between& b = at_.rows[static_cast<std::size_t>(y)];
    const std::size_t stride = static_cast<std::size_t>(at_.width) * 4;
    const std::uint16_t* across = at_.across->data();
    sample_run(across + static_cast<std::size_t>(b.before) * stride, across + static_cast<std::size_t>(b.after) * stride, b.share, row, first, end);
}

// Row `y` of the result round the picture: its sides if the picture's rows cross it, else all of it.
void fill_row(Picture& out, int picture_width, int picture_height, const Edges& edges, const Layout& at_, int y) {
    if (y >= at_.top && y < at_.top + picture_height) {
        fill_run(out, edges, at_, y, 0, 0, at_.left);
        fill_run(out, edges, at_, y, 1, at_.left + picture_width, at_.width);
        return;
    }
    fill_run(out, edges, at_, y, y < at_.top ? 2 : 3, 0, at_.width);
}

}  // namespace

const Picture& SideFill::fill(const StillPicture& still, const Picture& upscaled, int width, int height) {
    width = std::max(width, upscaled.width);
    height = std::max(height, upscaled.height);
    const bool same_sizes = out_.width == width && out_.height == height && shown_width_ == upscaled.width && shown_height_ == upscaled.height;
    const auto count = static_cast<std::size_t>(still.width) * static_cast<std::size_t>(still.height);
    bool remade = false;
    if (!same_sizes || pixels_.size() != count || !core::same_bytes(pixels_.data(), still.pixels, count) || palette_ != *still.palette) {
        // Indices and palette can change with no colour changing (unused entries, bits a small palette leaves out): what's round the
        // picture is made again only when the colours or the sizes do.
        pixels_.assign(still.pixels, still.pixels + count);
        palette_ = *still.palette;
        Picture game = picture_of(still.pixels, still.width, still.height, *still.palette);
        const bool same_colours = same_sizes && core::same_bytes(game_.rgba, game.rgba);
        game_ = std::move(game);
        if (!same_colours) make_sides(upscaled.width, upscaled.height, width, height);
        remade = !same_colours;
    }
    const int left = (width - upscaled.width) / 2;
    const int top = (height - upscaled.height) / 2;
    if (remade) changed_.include(same_sizes ? PictureChange{{}, width - left - upscaled.width, height - top - upscaled.height} : PictureChange{{0, height}, 0, 0});
    // The picture itself, as much of it as may have changed: all of it if it isn't a cache's, as what's drawn over a page isn't in
    // the game's pixels. A page a megabyte, a copy the A12 spent a tenth of its time on.
    const StyledCache* from = still.shown != nullptr && &still.shown->last() == &upscaled ? still.shown : nullptr;
    const PictureRows rows = same_sizes && from != nullptr && from == shown_from_ ? from->changed_since(shown_version_) : PictureRows{0, upscaled.height};
    shown_from_ = from;
    shown_version_ = from != nullptr ? from->version() : 0;
    for (int y = rows.top; y < rows.bottom; ++y) {
        std::memcpy(out_.rgba.data() + at(left, top + y, width), upscaled.rgba.data() + at(0, y, upscaled.width), static_cast<std::size_t>(upscaled.width) * 4);
    }
    changed_.include({{top + rows.top, top + rows.bottom}, 0, 0});
    return out_;
}

namespace {

// The result's columns that show the cover: the sides beside the picture, or all of them if above or below it does.
std::vector<ColumnSpan> covered_columns(const std::array<bool, 4>& plain, int shown_width, int shown_height, int width, int height) {
    const int left = (width - shown_width) / 2;
    if (shown_height < height && (!plain[2] || !plain[3])) return {{0, width}};
    std::vector<ColumnSpan> spans;
    if (!plain[0] && left > 0) spans.push_back({0, left});
    if (!plain[1] && left + shown_width < width) spans.push_back({left + shown_width, width});
    return spans;
}

}  // namespace

void SideFill::make_sides(int shown_width, int shown_height, int width, int height) {
    shown_width_ = shown_width;
    shown_height_ = shown_height;
    out_.width = width;
    out_.height = height;
    out_.rgba.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4);
    const int scale = game_.width > 0 ? std::max(1, shown_width / game_.width) : 1;
    const Edges edges = edges_of(game_);
    const std::vector<ColumnSpan> spans = covered_columns(edges.plain, shown_width, shown_height, width, height);
    Layout layout{width, (width - shown_width) / 2, (height - shown_height) / 2, {}, &across_};
    if (!spans.empty()) {
        // Only the cover's columns those sample, and their rows across only there: a fade's step makes the sides again.
        const int cover_width = (width + scale - 1) / scale;
        const int cover_height = (height + scale - 1) / scale;
        const int cover_across = (cover_width + kCoverStep - 1) / kCoverStep;
        const std::vector<Between> columns = between(width, (cover_width * scale - width) / 2.0, scale, cover_across);
        std::vector<ColumnSpan> sampled;
        sampled.reserve(spans.size());
        for (const ColumnSpan& span : spans) sampled.push_back({columns[static_cast<std::size_t>(span.first)].before, columns[static_cast<std::size_t>(span.end - 1)].after + 1});
        const Picture cover = blurred_cover(game_, cover_width, cover_height, sampled);
        layout.rows = between(height, (cover_height * scale - height) / 2.0, scale, cover.height);
        across_rows(cover, columns, spans, across_);
    }
    enhance::parallel_rows(height, [&](int first, int end) {
        for (int y = first; y < end; ++y) fill_row(out_, shown_width, shown_height, edges, layout, y);
    });
}

}  // namespace presentation
