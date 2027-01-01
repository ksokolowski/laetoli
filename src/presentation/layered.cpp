// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "presentation/layered.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <optional>

#include "core/same_bytes.hpp"
#include "presentation/backdrop_tone.hpp"
#include "presentation/colour_look.hpp"
#include "presentation/banner_text.hpp"
#include "presentation/enhance/parallel_rows.hpp"
#include "presentation/enhance/upscale.hpp"
#include "presentation/frame_counters.hpp"
#include "presentation/layered_chunks.hpp"
#include "presentation/layered_draw.hpp"
#include "presentation/menu/menu_draw.hpp"

namespace presentation {
namespace {

using systems::kViewHeight;

constexpr int kWidth = core::IndexedFrame::kWidth;
constexpr int kHeight = core::IndexedFrame::kHeight;

// The bar's own 23 rows, and where an HD face puts its words: the panel's top rows for the labels, the game's cells below for the
// values. The face, the hearts and the bonus corner stay the page's pictures; everything else the face composes.
constexpr int kStatusStripRows = 23;  // the panel's own; the page's last row (199) keeps its own
constexpr int kLivesTextLeft = 24;
constexpr int kEnergyTextLeft = 200, kEnergyTextRight = 247;

// Where the game's own glyphs put their ink, in the bar's pixels, as ALLFONTS draws them: the HD face fills each of these exactly.
struct InkBox {
    int left, top, width, height;
};
constexpr InkBox kLivesLabel{25, 3, 25, 4}, kScoreLabel{113, 3, 28, 4}, kEnergyLabel{206, 3, 32, 4}, kTimes{27, 12, 7, 7};
constexpr int kLivesCell = 40, kScoreCell = 72, kCellTop = 9, kCellPitch = 16;  // a digit's 16 by 12 cell
constexpr InkBox kDigitInk{1, 1, 12, 9}, kOneInk{2, 1, 10, 9};  // a digit's gold in its cell; the 1 is narrower

// The palette entries the bar's glyphs are drawn in: the labels' white, the digits' light and gold, the edge and the shade.
constexpr std::uint8_t kLabelInk = 15, kDigitLight = 2, kDigitGold = 7, kEdge = 6, kShade = 13;

// A place on the bar the face writes over, in the bar's own pixels: the panel's old words and its value cells.
struct ComposedArea {
    int left, right, top, bottom;  // all inclusive
};

constexpr std::array<ComposedArea, 3> kComposedAreas{{
    {kLivesTextLeft, 67, 1, 21},           // LIVES, its X and the lives' cell
    {68, 199, 1, 21},                      // SCORE and its value cells
    {kEnergyTextLeft, kEnergyTextRight, 1, 8},  // ENERGY over the hearts, which keep their own rows
}};

bool composed(int x, int y) {
    for (const ComposedArea& area : kComposedAreas) {
        if (x >= area.left && x <= area.right && y >= area.top && y <= area.bottom) return true;
    }
    return false;
}

std::size_t index(int x, int y, int width) { return static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x); }




}  // namespace

bool LayeredPicture::same_page(const systems::SceneLayers& layers) {
    if (layers.page != 0 && layers.page == found_.page && generation_ == found_.generation) return true;
    found_ = {};
    found_.page = layers.page;
    found_.generation = generation_;
    return false;
}

// The chunks a picture wants and hasn't, each made on a core of its own: a page that shows many new ones makes them at once. One alone
// is made with its scaler's rows on all of them, as parallel_items would keep it to one.
void LayeredPicture::make_chunks(const std::vector<Wanted>& wanted, const std::vector<std::uint8_t>& palette, const PictureStyle& style) {
    std::vector<Chunk> made(wanted.size());
    if (wanted.size() == 1) {
        made[0] = made_chunk(wanted[0].second, palette, style);
    } else {
        enhance::parallel_items(static_cast<int>(wanted.size()), [&](int from, int to) {
            for (int i = from; i < to; ++i) made[static_cast<std::size_t>(i)] = made_chunk(wanted[static_cast<std::size_t>(i)].second, palette, style);
        });
    }
    for (std::size_t i = 0; i < wanted.size(); ++i) {
        const Chunk& kept = chunks_[wanted[i].first] = std::move(made[i]);
        count_kept(chunk_bytes(kept));
        ++made_[0];
    }
}

const LayeredPicture::Chunk& LayeredPicture::placed_chunk(ChunkKey key) {
    Chunk& found = chunks_.at(key);
    found.used = turn_;
    if (found.ahead) {
        found.ahead = false;
        ++shown_ahead_;
    }
    return found;
}

// The backdrop, `beside` pixels more each side and `over` more above and below, filled past its edges by its recipe, with its edges in
// the scaler's margin, and toned: made again only if it's another, another size or by another recipe.
const Picture& LayeredPicture::backdrop(const systems::Backdrop& from, const systems::FillRecipe& fill, int beside, int over, const std::vector<std::uint8_t>& palette, const PictureStyle& style) {
    const std::vector<std::uint8_t>& source = *from;
    const bool same = backdrop_from_ != nullptr && (from == backdrop_from_ || core::same_bytes(source, *backdrop_from_));
    backdrop_from_ = from;
    if (same && &fill == backdrop_fill_ && beside == backdrop_beside_ && over == backdrop_over_) return backdrop_;  // recipes are statics
    constexpr int kRows = systems::kBackdropRows;
    const int w = kWidth + 2 * beside + 2 * kMargin;
    const int h = kRows + 2 * over + 2 * kMargin;
    std::vector<std::uint16_t> pixels(index(0, h, w));
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) pixels[index(x, y, w)] = systems::filled_index(source, fill, x - kMargin - beside, y - kMargin - over);
    }
    ++backdrops_made_;
    ++made_[3];
    backdrop_beside_ = beside;
    backdrop_over_ = over;
    backdrop_fill_ = &fill;
    std::vector<std::uint8_t> rgba = rgba_of(pixels, palette);
    tone_backdrop(rgba, w, h, kMargin + beside, kMargin + over, fill, palette);
    if (colour_look().sky_gradient) shade_sky(rgba, w, h);
    backdrop_ = upscaled_inner(rgba, w, h, style_scale(style), style.profile);
    backdrop_solid_ = true;
    for (std::size_t i = 3; i < backdrop_.rgba.size(); i += 4) backdrop_solid_ = backdrop_solid_ && backdrop_.rgba[i] == 0xff;
    return backdrop_;
}

const Picture& LayeredPicture::element(const systems::LayerImage& image, const std::vector<std::uint8_t>& palette, const PictureStyle& style) {
    const auto found = elements_.find(&image);
    if (found != elements_.end()) {
        found->second.used = turn_;
        if (found->second.ahead) {
            found->second.ahead = false;
            ++sprites_shown_ahead_;
        }
        return found->second.picture;
    }
    const int width = image.width + 2 * kMargin;
    const int height = image.height + 2 * kMargin;
    std::vector<std::uint8_t> rgba(index(0, height, width) * 4, 0);
    for (int y = 0; y < image.height; ++y) {
        for (int x = 0; x < image.width; ++x) {
            const std::size_t from = index(x, y, image.width);
            if (image.opaque[from] == 0) continue;
            const Rgba c = colour_of(image.colour[from], palette);
            std::copy(c.begin(), c.end(), rgba.begin() + static_cast<std::ptrdiff_t>(index(x + kMargin, y + kMargin, width) * 4));
        }
    }
    const Element& made = elements_[&image] = {upscaled_inner(rgba, width, height, style_scale(style), style.profile), turn_};
    count_kept(element_bytes(made));
    ++made_[1];
    return made.picture;
}

const Picture& LayeredPicture::sprite_element(const systems::LayerSprite& sprite, const std::vector<std::uint8_t>& palette, const PictureStyle& style, const StatusHud& hud) {
    const systems::LayerImage& image = *sprite.image;
    if (!hud.ready() || sprite.flipped || sprite.look != 0 || !in_effect_slot(sprite.slot)) return element(image, palette, style);
    const Picture& banner = banner_element(image, sprite.frame, palette, style, hud);
    return banner.width == 0 ? element(image, palette, style) : banner;
}

bool LayeredPicture::warm_banner(const systems::LayerImage& image, std::uint16_t frame, const std::vector<std::uint8_t>& palette, const PictureStyle& style, const StatusHud& hud) {
    if (!hud.ready() || palette != palette_ || !(style == style_) || banners_.find(&image) != banners_.end()) return false;
    banner_element(image, frame, palette, style, hud);
    return true;
}

// An effect's frame in the face, made once; an empty picture if it isn't a word or a score.
const Picture& LayeredPicture::banner_element(const systems::LayerImage& image, std::uint16_t frame, const std::vector<std::uint8_t>& palette, const PictureStyle& style, const StatusHud& hud) {
    const auto found = banners_.find(&image);
    if (found != banners_.end()) {
        found->second.used = turn_;
        return found->second.picture;
    }
    Element& made = banners_[&image] = {{}, turn_};
    const std::optional<BannerLayout> layout = banner_layout(frame, image);
    if (layout) {
        const Picture none;
        made.picture = banner_picture(*layout, image, layout->keep_to >= 0 ? element(image, palette, style) : none, style_scale(style), palette, *hud.face);
        ++made_[1];
    }
    count_kept(element_bytes(made));
    return made.picture;
}

// Bytes mixed into a key eight at a time, the last few one by one.
std::uint64_t mixed_bytes(std::uint64_t key, const std::uint8_t* bytes, std::size_t size) {
    std::size_t i = 0;
    for (; i + 8 <= size; i += 8) {
        std::uint64_t word = 0;
        std::memcpy(&word, bytes + i, sizeof word);
        key = mixed(key, word);
    }
    for (; i < size; ++i) key = mixed(key, bytes[i]);
    return key;
}

// A bar picture's key: the bytes it's made from, and what it says, which the face writes over those bytes in its own way.
std::uint64_t status_key_of(const core::IndexedFrame& page, const systems::SceneLayers& layers, bool again) {
    std::uint64_t key = 1469598103934665603ULL;
    if (!again) return mixed_bytes(key, page.pixels.data() + static_cast<std::ptrdiff_t>(kViewHeight) * kWidth, static_cast<std::size_t>(kHeight - kViewHeight) * kWidth) | 1;
    key = mixed_bytes(key, layers.status.data(), layers.status.size());
    key = mixed(key, static_cast<std::uint64_t>(layers.status_values.lives));
    key = mixed(key, static_cast<std::uint64_t>(layers.status_values.score));
    key = mixed(key, static_cast<std::uint64_t>(layers.status_values.energy));
    key = mixed(key, static_cast<std::uint64_t>(layers.status_values.letters));
    return key | 1;
}

// The bar's own pixels, its margins its edge columns. At a face the places the face composes are the panel's own background, so no
// glyph of the page's remains under it; everything else, the face, the hearts, the bonus corner and the bar's edges, is the page's.
std::vector<std::uint8_t> status_rgba_of(const core::IndexedFrame& page, const systems::SceneLayers& layers, bool again, const std::vector<std::uint8_t>& palette) {
    constexpr int kRows = kHeight - kViewHeight;
    constexpr int kW = kWidth + 2 * kMargin;
    constexpr int kH = kRows + 2 * kMargin;
    std::vector<std::uint8_t> rgba(index(0, kH, kW) * 4);
    const std::uint8_t backdrop = again ? layers.status[index(0, 1, kWidth)] : 0;  // the panel's flat background, one row in
    for (int y = 0; y < kH; ++y) {
        for (int x = 0; x < kW; ++x) {
            const int px = std::clamp(x - kMargin, 0, kWidth - 1);
            const int py = std::clamp(y - kMargin, 0, kRows - 1);
            const bool from_strip = again && py < kStatusStripRows;
            const std::uint8_t pixel = from_strip ? (composed(px, py) ? backdrop : layers.status[index(px, py, kWidth)])
                                                  : page.pixels[index(px, kViewHeight + py, kWidth)];
            const Rgba c = colour_of(pixel, palette);
            std::copy(c.begin(), c.end(), rgba.begin() + static_cast<std::ptrdiff_t>(index(x, y, kW) * 4));
        }
    }
    return rgba;
}

std::uint32_t argb_of(std::uint8_t pixel, const std::vector<std::uint8_t>& palette) {
    const Rgba c = colour_of(pixel, palette);
    return 0xff000000U | static_cast<std::uint32_t>(c[0]) << 16 | static_cast<std::uint32_t>(c[1]) << 8 | c[2];
}

// The bar's labels and values in its face, each where the game's glyph has its ink and in the bar's own colours: the labels white,
// the X too, the digits gold under a light top, all with the glyphs' black edge and a shade right and down.
void draw_status_text(Canvas& canvas, const core::StatusShown& values, const StatusHud& hud, int scale, const std::vector<std::uint8_t>& palette) {
    const std::uint32_t edge = argb_of(kEdge, palette);
    const std::uint32_t shade = argb_of(kShade, palette);
    const std::uint32_t white = argb_of(kLabelInk, palette);
    const std::uint32_t gold = argb_of(kDigitGold, palette);
    const TextStyle label{white, white, white, 0.5f, edge, shade, 1, 1, white};
    const TextStyle digit{argb_of(kDigitLight, palette), gold, gold, 0.3f, edge, shade, 1, 1, gold};
    // The labels are 4 pixels high with gaps a pixel wide, so a whole pixel's edge would fill them: theirs is half, the digits' whole.
    const auto put = [&](const InkBox& box, const std::string& text, const TextStyle& style) {
        const int edge = &style == &label ? std::max(scale / 2, 1) : scale;
        hud.face->draw_fitted(canvas, {box.left * scale, box.top * scale, box.width * scale, box.height * scale}, text, style, edge);
    };
    const auto put_digit = [&](int cell, int value) {
        const InkBox& ink = value == 1 ? kOneInk : kDigitInk;
        put({cell + ink.left, kCellTop + ink.top, ink.width, ink.height}, std::to_string(value), digit);
    };
    put(kLivesLabel, "LIVES:", label);
    put(kScoreLabel, "SCORE:", label);
    put(kEnergyLabel, "ENERGY:", label);
    if (values.lives >= 0) {
        put(kTimes, "X", label);
        put_digit(kLivesCell, std::min(values.lives, 9));
    }
    if (values.score >= 0) {
        for (std::size_t i = 0; i < values.score_glyphs.size(); ++i) put_digit(kScoreCell + static_cast<int>(i) * kCellPitch, values.score_glyphs[i]);
    }
}

// Every digit in every cell and every label the bar can show, drawn once where nothing shows them, so the face keeps their glyphs
// before a value first needs one: on the A12 a redraw from the font was about 10 ms. Each cell's own, as a glyph's place shifts it by
// a part of a pixel that differs from cell to cell in its last bits.
void ready_status_glyphs(const StatusHud& hud, int scale, const std::vector<std::uint8_t>& palette) {
    Canvas scratch{kWidth, kHeight - kViewHeight, scale};
    core::StatusShown values;
    values.score = 0;
    for (std::uint8_t digit = 0; digit <= 9; ++digit) {
        values.lives = digit;
        values.score_glyphs.fill(digit);
        draw_status_text(scratch, values, hud, scale, palette);
    }
}

const Picture& LayeredPicture::status(const core::IndexedFrame& page, const systems::SceneLayers& layers, const StatusHud& hud, const std::vector<std::uint8_t>& palette, const PictureStyle& style) {
    constexpr int kRows = kHeight - kViewHeight;
    if (found_.status && status_key_ != 0) return status_;  // this page's, keyed already
    found_.status = true;
    const bool again = hud.ready() && layers.status.size() == static_cast<std::size_t>(kWidth) * static_cast<std::size_t>(kStatusStripRows);
    const std::uint64_t key = status_key_of(page, layers, again);
    if (key == status_key_) return status_;
    status_key_ = key;
    ++made_[2];
    status_ = upscaled_inner(status_rgba_of(page, layers, again, palette), kWidth + 2 * kMargin, kRows + 2 * kMargin, style_scale(style), style.profile);
    if (again) {
        const int scale = style_scale(style);
        if (std::make_pair(hud.face, scale) != status_glyphs_) ready_status_glyphs(hud, scale, palette);
        status_glyphs_ = {hud.face, scale};
        Canvas canvas = canvas_of(status_, kWidth, kRows, scale);
        draw_status_text(canvas, layers.status_values, hud, scale, palette);
        picture_of(canvas, status_);
    }
    return status_;
}

const Picture& LayeredPicture::compose(const systems::SceneLayers& layers, const core::IndexedFrame& page, const std::vector<std::uint8_t>& palette, const PictureStyle& style) {
    return compose(layers, page, palette, style, placed(layers, style_scale(style)));
}

// A see-through chunk and the backdrop under it at once, as blitting the backdrop then the chunk would: by its rows' runs, the clear
// copied from the backdrop, the solid from the chunk (the backdrop's alpha being opaque too), and only the part-clear blended. False,
// and nothing drawn, if the backdrop doesn't cover it.
bool LayeredPicture::over_backdrop(Picture& canvas, const PlacedChunk& p, int top, int bottom, const PlacedBackdrop& back) {
    const Picture& part = p.chunk->picture;
    const Picture& under = *back.picture;
    const int first = std::max(0, -p.x);
    const int last = std::min(part.width, canvas.width - p.x);
    const int first_row = std::max(0, top - p.y);
    const int last_row = std::min(part.height, bottom - p.y);
    if (first >= last || first_row >= last_row) return true;
    if (p.x + first < back.x || p.x + last > back.x + under.width || p.y + first_row < back.y || p.y + last_row > back.y + under.height) return false;
    for (int row = first_row; row < last_row; ++row) {
        // Each from the chunk's first column on the canvas.
        const RowAt at{&canvas.rgba[index(p.x + first, p.y + row, canvas.width) * 4], &part.rgba[index(first, row, part.width) * 4],
                       &under.rgba[index(p.x + first - back.x, p.y + row - back.y, under.width) * 4]};
        const auto r = static_cast<std::size_t>(row);
        draw_runs(at, p.chunk->runs.data() + p.chunk->row_runs[r], p.chunk->runs.data() + p.chunk->row_runs[r + 1], first, last);
    }
    return true;
}

// The keys of the chunks in `range` (first column and row, and one past the last), row by row, and those of them not kept yet.
// A page's other pictures have the chunks its first had, unless the view between pages has moved onto others.
std::vector<LayeredPicture::Wanted> LayeredPicture::find_chunks(const systems::SceneLayers& layers, const std::array<int, 4>& range) {
    std::vector<Wanted> wanted;
    if (!found_.keys.empty() && range == found_.chunks) return wanted;
    found_.chunks = range;
    found_.keys.clear();
    tiles_.fill(layers.tiles, range[0] * kChunkTiles - 1, range[1] * kChunkTiles - 1, (range[2] - range[0]) * kChunkTiles + 2, (range[3] - range[1]) * kChunkTiles + 2);
    for (int cy = range[1]; cy < range[3]; ++cy) {
        for (int cx = range[0]; cx < range[2]; ++cx) {
            const NearTiles near = near_tiles(tiles_, cx, cy);
            const ChunkKey key = keys_.key(near, tiles_, cx, cy);
            found_.keys.push_back(key);
            const auto same = [key](const Wanted& w) { return w.first == key; };
            if (chunks_.count(key) == 0 && std::none_of(wanted.begin(), wanted.end(), same)) wanted.emplace_back(key, near);
        }
    }
    return wanted;
}

void LayeredPicture::place_background(const systems::SceneLayers& layers, const Placement& at, const Frame& f, const std::vector<std::uint8_t>& palette, const PictureStyle& style) {
    const int beside = layers.wide - kWidth;
    const int over = layers.tall - kViewHeight;
    now_.back = {};
    if (layers.backdrop != nullptr) {
        const bool have = found_.backdrop && beside == backdrop_beside_ && over == backdrop_over_;  // this page's, compared already
        now_.back = {have ? &backdrop_ : &backdrop(layers.backdrop, *layers.fill, beside, over, palette, style), f.left - beside * f.scale, f.above + f.top - over * f.scale};
        found_.backdrop = true;
    }
    now_.backdrops_made = backdrops_made_;
    // The chunks cover the view, each its own square: the backdrop is wanted only under one it shows through.
    const int side = kChunkPixels * f.scale;
    const std::array<int, 4> range{first_chunk(at.origin_x, side), first_chunk(at.origin_y, side), first_chunk(at.origin_x + canvas_.width - 1, side) + 1,
                                   first_chunk(at.origin_y + f.bottom - f.top - 1, side) + 1};
    now_.chunk_columns = range[2] - range[0];
    const std::vector<Wanted> wanted = find_chunks(layers, range);
    if (!wanted.empty()) make_chunks(wanted, palette, style);
    now_.chunks.clear();
    std::size_t at_key = 0;
    for (int cy = range[1]; cy < range[3]; ++cy) {
        for (int cx = range[0]; cx < range[2]; ++cx) now_.chunks.push_back({&placed_chunk(found_.keys[at_key++]), cx * side - at.origin_x, cy * side - at.origin_y + f.top});
    }
}

namespace {

// What ORed pixels show, as a number: their bits and the colour each came out on the page.
std::uint64_t pixels_key(const systems::LayerPixels& p, const core::IndexedFrame& page) {
    std::uint64_t key = mixed(1469598103934665603ULL, p.bits);
    for (int bit = 0; bit < 8; ++bit) {
        if ((p.bits >> (7 - bit) & 1) != 0) key = mixed(key, page.pixels[index(p.x + bit, p.y, kWidth)]);
    }
    return key;
}

}  // namespace

void LayeredPicture::place_parts(const systems::SceneLayers& layers, const core::IndexedFrame& page, const Placement& at, const Frame& f, const std::vector<std::uint8_t>& palette, const PictureStyle& style,
                                 const StatusHud& hud) {
    constexpr int kByteBits = 8;
    now_.parts.clear();
    const auto put = [&](const Picture& picture, std::pair<int, int> where) {
        now_.parts.push_back({&picture, 0, where.first + f.left, where.second + f.above, picture.width, picture.height, 0});
    };
    for (const systems::LayerOp& op : layers.order) {
        if (op.kind == systems::LayerOp::Kind::Sprite) {
            put(sprite_element(layers.sprites[op.index], palette, style, hud), at.sprites[op.index]);
        } else if (op.kind == systems::LayerOp::Kind::Front) {
            put(element(*layers.fronts[op.index].image, palette, style), at.fronts[op.index]);
        } else {
            const systems::LayerPixels& p = layers.pixels[op.index];
            now_.parts.push_back({nullptr, op.index, p.x * f.scale + at.pixels_x + f.left, p.y * f.scale + at.pixels_y + f.above, kByteBits * f.scale, f.scale, pixels_key(p, page)});
        }
    }
}

// A chunk's rows [top, bottom) of the canvas, over the backdrop where it shows through.
void LayeredPicture::draw_chunk(const PlacedChunk& p, int side, int top, int bottom) {
    const Chunk& part = *p.chunk;
    const PlacedBackdrop& back = now_.back;
    if (back.picture != nullptr && !part.opaque && backdrop_solid_ && over_backdrop(canvas_, p, top, bottom, back)) return;
    if (back.picture != nullptr && !part.opaque) blit(canvas_, *back.picture, back.x, back.y, {std::max(top, p.y), std::min(bottom, p.y + side), p.x, p.x + side}, true);
    blit(canvas_, part.picture, p.x, p.y, {top, bottom}, part.opaque);
}

void LayeredPicture::draw_part(const PlacedPart& part, const Source& from, const Clip& clip) {
    if (part.picture != nullptr) {
        blit(canvas_, *part.picture, part.x, part.y, clip, false);
        return;
    }
    const systems::LayerPixels& p = from.layers.pixels[part.pixels];
    paint_pixels(canvas_, p, from.page, from.palette, from.scale, {part.x - p.x * from.scale, part.y - p.y * from.scale}, clip);
}

// Every chunk and part: the chunks in bands of rows, a core each, as each pixel is one chunk's.
void LayeredPicture::draw_whole(const Source& from, const Frame& f) {
    const int side = kChunkPixels * f.scale;
    black(canvas_, 0, 0, canvas_.width, f.top);
    enhance::parallel_rows(f.bottom - f.top, [&](int from_row, int to_row) {
        const int top = f.top + from_row;
        const int bottom = f.top + to_row;
        for (const PlacedChunk& p : now_.chunks) {
            if (p.y < bottom && p.y + side > top) draw_chunk(p, side, top, bottom);
        }
    });
    for (const PlacedPart& part : now_.parts) draw_part(part, from, {0, f.bottom});
    changed_ = {0, canvas_.height};
}

// The chunk columns and rows a part reaches, each [first, end): none if it's off the chunks.
LayeredPicture::Reach LayeredPicture::reach_of(const PlacedPart& part, int side) const {
    const int columns = now_.chunk_columns;
    const int rows = static_cast<int>(now_.chunks.size()) / columns;
    const int left = part.x - now_.chunks.front().x;
    const int top = part.y - now_.chunks.front().y;
    if (left + part.width <= 0 || top + part.height <= 0 || left >= columns * side || top >= rows * side) return {};
    return {std::max(left, 0) / side, std::min((left + part.width - 1) / side + 1, columns), std::max(top, 0) / side, std::min((top + part.height - 1) / side + 1, rows)};
}

// The chunks that aren't what the canvas has: another chunk there, or under a part that's moved, changed, come or gone. A part by its
// turn in the order, so what a pixel has over it, and in what order, is the same wherever no chunk is marked.
void LayeredPicture::mark_changed(int side) {
    changed_chunks_.assign(now_.chunks.size(), 0);
    for (std::size_t i = 0; i < now_.chunks.size(); ++i) changed_chunks_[i] = now_.chunks[i].chunk != drawn_.chunks[i].chunk ? 1 : 0;
    const auto mark = [&](const PlacedPart& part) {
        const Reach in = reach_of(part, side);
        for (int row = in.top; row < in.bottom; ++row) {
            for (int column = in.left; column < in.right; ++column) changed_chunks_[index(column, row, now_.chunk_columns)] = 1;
        }
    };
    for (std::size_t i = 0; i < std::max(now_.parts.size(), drawn_.parts.size()); ++i) {
        const bool is = i < now_.parts.size();
        const bool was = i < drawn_.parts.size();
        if (is && was && now_.parts[i] == drawn_.parts[i]) continue;
        if (is) mark(now_.parts[i]);
        if (was) mark(drawn_.parts[i]);
    }
}

// Only the chunks marked, and the parts over them: the rest of the canvas is the picture already.
void LayeredPicture::draw_changed(const Source& from, const Frame& f) {
    const int side = kChunkPixels * f.scale;
    mark_changed(side);
    for (std::size_t i = 0; i < now_.chunks.size(); ++i) {
        if (changed_chunks_[i] == 0) continue;
        const PlacedChunk& p = now_.chunks[i];
        draw_chunk(p, side, 0, f.bottom);
        changed_.include(std::max(p.y, 0), std::min(p.y + side, f.bottom));
    }
    for (const PlacedPart& part : now_.parts) {
        const Reach in = reach_of(part, side);
        for (int row = in.top; row < in.bottom; ++row) {
            for (int column = in.left; column < in.right; ++column) {
                const std::size_t i = index(column, row, now_.chunk_columns);
                const PlacedChunk& p = now_.chunks[i];
                if (changed_chunks_[i] != 0) draw_part(part, from, {std::max(p.y, 0), std::min(p.y + side, f.bottom), p.x, p.x + side});
            }
        }
    }
}

// The bar centred below the view, and either side of it its own rows run on: widescreen's gaps are the bar's colour, not black.
void LayeredPicture::draw_bar(const Picture& bar, int left, int top) {
    Picture& canvas = canvas_;
    blit(canvas, bar, left, top, {top, canvas.height}, true);
    for (int y = top; y < canvas.height; ++y) {
        const std::uint8_t* from_left = bar.rgba.data() + static_cast<std::ptrdiff_t>(index(0, y - top, bar.width)) * 4;
        const std::uint8_t* from_right = bar.rgba.data() + static_cast<std::ptrdiff_t>(index(bar.width - 1, y - top, bar.width)) * 4;
        for (int x = 0; x < left; ++x) std::copy(from_left, from_left + 4, canvas.rgba.begin() + static_cast<std::ptrdiff_t>(index(x, y, canvas.width)) * 4);
        for (int x = left + bar.width; x < canvas.width; ++x) std::copy(from_right, from_right + 4, canvas.rgba.begin() + static_cast<std::ptrdiff_t>(index(x, y, canvas.width)) * 4);
    }
    changed_.include(top, canvas.height);
}

const Picture& LayeredPicture::compose(const systems::SceneLayers& layers, const core::IndexedFrame& page, const std::vector<std::uint8_t>& palette, const PictureStyle& style, const Placement& at) {
    return compose(layers, page, palette, style, at, StatusHud{});
}

const Picture& LayeredPicture::compose(const systems::SceneLayers& layers, const core::IndexedFrame& page, const std::vector<std::uint8_t>& palette, const PictureStyle& style, const Placement& at, const StatusHud& hud) {
    const Timed timed(Stage::Compose);
    forget_if_changed(palette, style);
    same_page(layers);
    constexpr int kStatusRows = kHeight - kViewHeight;
    const int s = style_scale(style);
    // Where the game's view begins in the picture; a shake moves all of the view down, leaving black above it.
    const Frame f{s, at.view_x - at.origin_x, at.view_y - at.origin_y, layers.shake * s, layers.tall * s};
    canvas_.width = layers.wide * s;
    canvas_.height = (layers.tall + kStatusRows) * s;
    canvas_.rgba.resize(index(0, canvas_.height, canvas_.width) * 4);
    now_.width = canvas_.width;
    now_.height = canvas_.height;
    now_.frame = f;
    // The chunks cover the view below a shake's black rows, the parts go over them, and the status bar takes the rest.
    place_background(layers, at, f, palette, style);
    place_parts(layers, page, at, f, palette, style, hud);
    const Picture& bar = status(page, layers, hud, palette, style);
    now_.status = status_key_;
    const Source from{layers, page, palette, s};
    // With everything where the canvas has it, only what's changed is drawn. A shake's pictures are drawn whole: parts reach its black rows.
    const bool whole = !drawn_.whole || whole_always_ || f.top != 0 || !now_.laid_as(drawn_);
    if (whole) {
        draw_whole(from, f);
    } else {
        draw_changed(from, f);
    }
    if (whole || now_.status != drawn_.status) draw_bar(bar, (layers.wide - kWidth) / 2 * s, f.bottom);
    std::swap(now_, drawn_);
    drawn_.whole = true;
    return canvas_;
}

}  // namespace presentation
