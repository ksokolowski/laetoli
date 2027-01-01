// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "systems/draw_frame.hpp"

#include <algorithm>
#include <array>
#include <vector>

#include "core/places.hpp"
#include "core/word.hpp"
#include "systems/draw_tiles.hpp"
#include "systems/sprites.hpp"
#include "systems/tile_layout.hpp"

namespace systems {
namespace {

using core::as_signed;
using core::MapView;
using core::Planar;
using core::ProgramData;
using core::Records;
using core::State;
using core::Video;
using core::wrap16;
using layout::kRowBytes;

constexpr int kViewRows = 0xb0;
constexpr std::uint16_t kBackCopy = 0x3f40;

std::uint8_t reverse_bits(std::uint8_t b) {  // the table at cs:2f34
    std::uint8_t out = 0;
    for (int bit = 0; bit < 8; ++bit) out = static_cast<std::uint8_t>(out | (((b >> bit) & 1) << (7 - bit)));
    return out;
}

std::uint8_t rotate_right(std::uint8_t b, int by) { return static_cast<std::uint8_t>((b >> by) | (b << ((8 - by) & 7))); }

// What cs:2915 to cs:2dda work out once, for each pass over a sprite.
struct SpriteRows {
    const std::vector<std::uint8_t>& pixels;
    std::size_t start;
    int row_bytes;
    int height;
    std::size_t skipped_above;
    int rows;
    bool flipped;
    std::uint16_t first_at;
    int shift;
    int skipped_left;
    int drawn;
    bool cut_right;

    std::uint8_t read(int plane, int row, int k) const {
        const std::size_t first = start + static_cast<std::size_t>(plane) * static_cast<std::size_t>(row_bytes * height) + skipped_above +
                                  static_cast<std::size_t>(row) * static_cast<std::size_t>(row_bytes);
        const std::size_t at = first + static_cast<std::size_t>(flipped ? row_bytes - 1 - k : k);
        const std::uint8_t b = at < pixels.size() ? pixels[at] : std::uint8_t{0};
        return flipped ? reverse_bits(b) : b;
    }
};

// One source plane over the screen. What spills out of each byte goes into the next, and the last is dropped if the sprite's cut.
template <typename Write>
void sprite_pass(const SpriteRows& sr, int plane, Write write) {
    const auto low = static_cast<std::uint8_t>(~(0xff << sr.shift));
    for (int row = 0; row < sr.rows; ++row) {
        auto at = wrap16(sr.first_at + row * kRowBytes);
        std::uint8_t carry = 0;
        int k = 0;
        if (sr.skipped_left > 0) {
            k = sr.skipped_left;
            carry = static_cast<std::uint8_t>(sr.read(plane, row, k - 1) & low);
        }
        for (int i = 0; i < sr.drawn; ++i, ++k) {
            const std::uint8_t b = sr.read(plane, row, k);
            write(at, rotate_right(static_cast<std::uint8_t>((b & static_cast<std::uint8_t>(~low)) | carry), sr.shift));
            carry = static_cast<std::uint8_t>(b & low);
            at = wrap16(at + 1);
        }
        if (!sr.cut_right) write(at, rotate_right(carry, sr.shift));
    }
}

void or_all_planes(Planar& vram, std::uint16_t at, std::uint8_t bits) {
    for (int p = 0; p < Planar::kPlanes; ++p) vram.at(p, at) |= bits;
}

SpriteRows place_sprite(const Video& video, const ProgramData& data, std::uint16_t page, const SpriteDraw& sprite) {
    const auto index = static_cast<std::uint16_t>(sprite.frame * 2);
    const int row_bytes = data.byte(wrap16(0x7190 + index)) >> 3;
    const int height = data.byte(wrap16(0x7191 + index));
    SpriteRows sr{video.sprites, video.sprite_at.at(sprite.frame), row_bytes, height, 0, height, sprite.flipped, page, sprite.left & 7, 0, row_bytes, false};
    const int top = sprite.bottom - height;
    if (top < 0) {
        sr.rows += top;
        sr.skipped_above = static_cast<std::size_t>(-top) * static_cast<std::size_t>(row_bytes);
    } else {
        sr.first_at = wrap16(page + top * kRowBytes);
    }
    if (sprite.bottom > kViewRows) sr.rows -= sprite.bottom - kViewRows;
    const int column = sprite.left >> 3;
    if (column < 0) {
        sr.drawn += column;
        sr.skipped_left = -column;
    } else {
        sr.first_at = wrap16(sr.first_at + column);
        const int over = column + row_bytes - kRowBytes;
        if (over >= 0) {
            sr.drawn -= over;
            sr.cut_right = true;
        }
    }
    return sr;
}

}  // namespace

namespace {

core::SceneOp sprite_op(const SpriteDraw& sprite) {
    core::SceneOp op;
    op.frame = sprite.frame;
    op.flipped = sprite.flipped;
    op.look = static_cast<std::uint8_t>(sprite.look);
    op.left = static_cast<std::int16_t>(sprite.left);
    op.bottom = static_cast<std::int16_t>(sprite.bottom);
    op.slot = sprite.slot;
    op.in_world = sprite.in_world;
    op.world_x = static_cast<std::int16_t>(sprite.world_x);
    op.world_y = static_cast<std::int16_t>(sprite.world_y);
    return op;
}

}  // namespace

void note_margin_sprite(Video& video, const SpriteDraw& sprite) {
    if (sprite.frame >= video.sprite_at.size()) return;
    core::SceneOp op = sprite_op(sprite);
    op.margin = true;
    video.scene.add(op);
}

void draw_sprite(Video& video, const ProgramData& data, std::uint16_t page, const SpriteDraw& sprite) {
    // An empty animation (cs:638b at position 0, the frame after a new life) reads a frame number past the table. The original then draws from
    // whatever its address tables point to, which the engine doesn't hold.
    if (sprite.frame >= video.sprite_at.size()) return;
    video.scene.add(sprite_op(sprite));
    const SpriteRows sr = place_sprite(video, data, page, sprite);
    Planar& vram = video.vram;
    const bool cut = sr.skipped_left > 0 || sr.cut_right;
    if (sprite.look != SpriteLook::Flash) {
        sprite_pass(sr, 0, [&](std::uint16_t at, std::uint8_t bits) { vram.and_all_planes(at, static_cast<std::uint8_t>(~bits)); });
    }
    if (sprite.look == SpriteLook::Silhouette) return;
    if (sprite.look == SpriteLook::Flash) {
        // Uncut, only the mask's drawn. Cut, cs:2b36's loop carries on through three of the planes as well.
        for (int plane = 0; plane < (cut ? 4 : 1); ++plane) {
            sprite_pass(sr, plane, [&](std::uint16_t at, std::uint8_t bits) { or_all_planes(vram, at, bits); });
        }
        return;
    }
    for (int plane = 0; plane < Planar::kPlanes; ++plane) {
        sprite_pass(sr, plane + 1, [&](std::uint16_t at, std::uint8_t bits) { vram.at(plane, at) |= bits; });
    }
}

void copy_view_to_page(const State& s, Video& video) {
    video.scene.begin_page(s.back_page, {s.scroll_base, s.fine_y, s.camera_wrap_col, s.camera_wrap_row, s.shake, s.camera_col, s.camera_row});
    Planar& vram = video.vram;
    const int shake = static_cast<std::uint8_t>(s.shake);
    const int cleared = kRowBytes * shake;
    const int right = (0x14 - static_cast<std::uint8_t>(s.camera_wrap_col)) * 2;
    const int left = static_cast<std::uint8_t>(s.camera_wrap_col) * 2;
    int rows = 0xc0 - core::signed_byte(s.fine_y) - (as_signed(s.camera_wrap_row) << 4);
    int wrapped = 0;
    if (rows >= kViewRows || rows < 0) {
        rows = kViewRows - shake;
    } else {
        wrapped = kViewRows - rows - shake;
        if (wrapped < 0) {
            rows += wrapped;
            wrapped = 0;
        }
    }
    if (rows == 0) {
        rows = wrapped;
        wrapped = 0;
    }
    auto copy_rows = [&](std::uint16_t from, std::uint16_t to, int count) {
        for (int row = 0; row < count; ++row) {
            for (int i = 0; i < right; ++i) vram.copy_all_planes(wrap16(to + row * kRowBytes + i), wrap16(from + row * kRowBytes + i));
            for (int i = 0; i < left; ++i) {
                vram.copy_all_planes(wrap16(to + row * kRowBytes + right + i), wrap16(from + (row - 1) * kRowBytes + right + i));
            }
        }
    };
    const auto to = wrap16(s.back_page + cleared);
    copy_rows(wrap16(s.scroll_base + kRowBytes * s.fine_y), to, rows);
    copy_rows(wrap16(kBackCopy + left), wrap16(to + rows * kRowBytes), wrapped);
    for (int i = 0; i < cleared; ++i) {
        for (int p = 0; p < Planar::kPlanes; ++p) vram.at(p, wrap16(s.back_page + i)) = 0;
    }
}

void draw_first_view(State& s, const ProgramData& data, Video& video, MapView map) {
    std::uint16_t at = s.scroll_base;
    std::uint16_t tile = 0;
    for (int row = 0; row < 0xc; ++row) {
        for (int col = 0; col < 0x14; ++col) {
            at = draw_map_tile(s, data, video.vram, map.at(tile), at);
            tile = wrap16(tile + 1);
        }
        tile = wrap16(tile + 0xec);
        at = wrap16(at + 0x258);
    }
}

void wipe_step(core::State& s, int step) {
    constexpr int kWipeBand = 0x190;  // cs:3131: ten rows
    constexpr int kFirstBottomBand = 0x19f0;
    s.fine_y = 0;
    if (s.video == nullptr) return;
    s.video->scene.wipe = {core::Scene::Wipe::Kind::Close, step};
    const auto top = static_cast<std::uint16_t>(s.front_page + step * kWipeBand);
    black_band(*s.video, top);
    black_band(*s.video, static_cast<std::uint16_t>(top + kFirstBottomBand - 2 * step * kWipeBand));
}

namespace {

constexpr int kPageBytes = 8000;
constexpr double kStepSeconds = 2 / 70.086;  // two of the screen's retraces, cs:30c6 and cs:306a

void show_step(const State& s) {
    if (s.show_page) s.show_page(kStepSeconds);
}

}  // namespace

void close_view(State& s) {
    for (int step = 0; step < kWipeSteps; ++step) {
        wipe_step(s, step);
        show_step(s);
    }
}

void open_view(const State& s) {
    if (s.video == nullptr) return;
    for (int step = 0; step < kRevealSteps; ++step) {
        reveal_columns(s, *s.video, step);
        show_step(s);
    }
}

// The page is already whole, as the frame loop needs it, so this draws over a copy's worth and puts it back. Nothing's asked of it but the showing.
void open_level_view(const State& s) {
    if (s.video == nullptr || !s.show_page) return;
    Planar& vram = s.video->vram;
    std::array<std::array<std::uint8_t, kPageBytes>, Planar::kPlanes> kept{};
    for (int p = 0; p < Planar::kPlanes; ++p) {
        for (int i = 0; i < kPageBytes; ++i) {
            const auto at = wrap16(s.front_page + i);
            kept[p][i] = vram.at(p, at);
            vram.at(p, at) = 0;
        }
    }
    open_view(s);
    for (int p = 0; p < Planar::kPlanes; ++p) {
        for (int i = 0; i < kPageBytes; ++i) vram.at(p, wrap16(s.front_page + i)) = kept[p][i];
    }
    s.video->scene.wipe = {core::Scene::Wipe::Kind::Open, kRevealSteps};
}

void black_band(Video& video, std::uint16_t at) {
    video.scene.drawn_over(at);
    for (int plane = 0; plane < Planar::kPlanes; ++plane) {
        for (int i = 0; i < 10 * kRowBytes; ++i) video.vram.at(plane, wrap16(at + i)) = 0;
    }
}

void reveal_columns(const State& s, Video& video, int step) {
    video.scene.drawn_over(s.front_page);
    video.scene.wipe = {core::Scene::Wipe::Kind::Open, step};
    const int left = 0x14 - 2 * step;
    for (const int first : {left, left + 4 * step}) {
        for (int col = first; col < first + 2; ++col) {
            for (int row = 0; row < kViewRows; ++row) {
                video.vram.copy_all_planes(wrap16(s.front_page + row * kRowBytes + col), wrap16(s.back_page + row * kRowBytes + col));
            }
        }
    }
}

void or_view_byte(Video& video, std::uint16_t at, std::uint8_t bits) {
    core::SceneOp op;
    op.kind = core::SceneOp::Kind::Pixels;
    op.at = at;
    op.bits = bits;
    op.planes = 0xf;
    video.scene.add(op);
    or_all_planes(video.vram, at, bits);
}

void copy_view_to_front(const State& s, Video& video) {
    video.scene.drawn_over(s.front_page);
    video.scene.wipe = {core::Scene::Wipe::Kind::Open, kRevealSteps};  // the back page's view, whole
    // From the middle out, in pairs of columns that stop short of the first two.
    for (int col = 2; col < kRowBytes; ++col) {
        for (int row = 0; row < kViewRows; ++row) {
            video.vram.copy_all_planes(wrap16(s.front_page + row * kRowBytes + col), wrap16(s.back_page + row * kRowBytes + col));
        }
    }
}

std::array<std::uint8_t, 10> score_digits(std::uint32_t score, const ProgramData& data) {
    std::array<std::uint8_t, 10> digits{};
    for (int i = 0; i < 10; ++i) {
        const auto at = static_cast<std::uint16_t>(0x6f82 - i * 4);
        const std::uint32_t power = static_cast<std::uint32_t>(data.word(at)) << 16 | data.word(wrap16(at + 2));
        while (power != 0 && score >= power) {
            score -= power;
            ++digits[static_cast<std::size_t>(i)];
        }
    }
    return digits;
}

namespace {

constexpr std::uint16_t kStatusBar = 0x1b80, kStatusBytes = 0x398;
constexpr std::uint16_t kFontPanel = 0x7b0;

std::uint8_t font_byte(const Video& video, std::size_t at) { return at < video.fonts.size() ? video.fonts[at] : std::uint8_t{0}; }

// cs:473d
void draw_glyph(State& s, std::uint8_t glyph, std::uint16_t at) {
    Video& video = *s.video;
    std::size_t from = std::size_t{0xe60} + kFontPanel + glyph * std::size_t{0x60};
    for (int plane = 0; plane < Planar::kPlanes; ++plane) {
        for (int row = 0; row < 0xc; ++row) {
            const auto there = wrap16(at + row * kRowBytes);
            video.vram.at(plane, there) = font_byte(video, from++);
            video.vram.at(plane, wrap16(there + 1)) = font_byte(video, from++);
        }
    }
}

// cs:46ee: the letters' corner of the bar, as it was.
void restore_letters(State& s) {
    Video& video = *s.video;
    constexpr int kFirst = 0x21;
    for (int plane = 0; plane < Planar::kPlanes; ++plane) {
        const std::size_t base = std::size_t{kFontPanel} + static_cast<std::size_t>(plane) * kStatusBytes + kFirst;
        for (int row = 0; row < 0x17; ++row) {
            for (int i = 0; i < 6; ++i) {
                video.vram.at(plane, wrap16(s.back_page + kStatusBar + kFirst + row * kRowBytes + i)) =
                    font_byte(video, base + static_cast<std::size_t>(row * kRowBytes + i));
            }
        }
    }
}

// Each of these keeps what it showed in the scene, as the bar's numbers.
void draw_lives(State& s, std::uint8_t lives) {
    s.video->scene.status.lives = lives;
    draw_glyph(s, lives, wrap16(s.back_page + 0x1ced));
}

void draw_score(State& s, const ProgramData& data, std::uint32_t score) {
    s.video->scene.status.score = score;
    const auto digits = score_digits(score, data);
    auto at = wrap16(s.back_page + 0x1cf1);
    for (std::size_t i = 4; i < digits.size(); ++i) {
        s.video->scene.status.score_glyphs[i - 4] = digits[i];
        draw_glyph(s, digits[i], at);
        at = wrap16(at + 2);
    }
    s.video->scene.status.score_glyphs[6] = 0;
    draw_glyph(s, 0, at);
}

void draw_energy(State& s, std::uint8_t energy) {
    s.video->scene.status.energy = energy;
    auto at = wrap16(s.back_page + 0x1d01);
    for (int i = 0; i < 3; ++i) {
        draw_glyph(s, i < energy ? 0xa : 0xb, at);
        at = wrap16(at + 2);
    }
}

void draw_letters(State& s, const ProgramData& data, std::uint8_t letters) {
    s.video->scene.status.letters = letters;
    restore_letters(s);
    for (int i = 0; i < 5; ++i) {
        if (((letters >> i) & 1) != 0) {
            draw_glyph(s, static_cast<std::uint8_t>(0xc + i), wrap16(s.back_page + data.word(static_cast<std::uint16_t>(0x6f86 + i * 2))));
        }
    }
}

}  // namespace

void draw_status_panel(const State& s, Video& video) {
    video.scene.status = {};
    for (int plane = 0; plane < Planar::kPlanes; ++plane) {
        for (int i = 0; i < kStatusBytes; ++i) {
            const std::uint8_t b = font_byte(video, std::size_t{kFontPanel} + static_cast<std::size_t>(plane) * kStatusBytes + static_cast<std::size_t>(i));
            video.vram.at(plane, wrap16(s.back_page + kStatusBar + i)) = b;
            video.vram.at(plane, wrap16(s.front_page + kStatusBar + i)) = b;
        }
    }
}

void draw_status_bar(State& s, const ProgramData& data) {
    Records& r = s.records;
    if (s.dying != 0) return;
    const bool has_video = s.video != nullptr;
    bool drew = false;
    if (r.b(0x6ca4) != r.b(core::place::kLives)) {
        r.set_b(0x6ca4, r.b(core::place::kLives));
        if (has_video) draw_lives(s, std::min<std::uint8_t>(r.b(core::place::kLives), 9));
        drew = true;
    }
    if (r.w(0x6ca0) != r.w(0x6c0e) || r.w(0x6ca2) != r.w(0x6c10)) {
        r.set_w(0x6ca0, r.w(0x6c0e));
        r.set_w(0x6ca2, r.w(0x6c10));
        if (has_video) draw_score(s, data, static_cast<std::uint32_t>(r.w(0x6c10)) << 16 | r.w(0x6c0e));
        drew = true;
    }
    if (r.b(0x6ca5) != r.b(core::place::kEnergy)) {
        r.set_b(0x6ca5, r.b(core::place::kEnergy));
        if (has_video) draw_energy(s, r.b(core::place::kEnergy));
        drew = true;
    }
    if (s.letters_flash != 0) {
        r.set_b(0x6ca6, 0xff);
        if (has_video) draw_letters(s, data, (s.frame_count & 1) != 0 ? 0x1f : 0);
        drew = true;
    } else if (r.b(0x6ca6) != r.b(0x6ca7)) {
        r.set_b(0x6ca6, r.b(0x6ca7));
        if (has_video) draw_letters(s, data, r.b(0x6ca7));
        drew = true;
    }
    if (drew && has_video) {
        for (int i = 0; i < kStatusBytes; ++i) s.video->vram.copy_all_planes(wrap16(s.front_page + kStatusBar + i), wrap16(s.back_page + kStatusBar + i));
    }
}

void draw_status_shown(State& s, const ProgramData& data, const core::StatusShown& shown) {
    Video& video = *s.video;
    for (int plane = 0; plane < Planar::kPlanes; ++plane) {
        for (int i = 0; i < kStatusBytes; ++i) {
            video.vram.at(plane, wrap16(s.back_page + kStatusBar + i)) = font_byte(video, std::size_t{kFontPanel} + static_cast<std::size_t>(plane) * kStatusBytes + static_cast<std::size_t>(i));
        }
    }
    if (shown.lives >= 0) draw_lives(s, static_cast<std::uint8_t>(shown.lives));
    if (shown.score >= 0) draw_score(s, data, static_cast<std::uint32_t>(shown.score));
    if (shown.energy >= 0) draw_energy(s, static_cast<std::uint8_t>(shown.energy));
    if (shown.letters >= 0) draw_letters(s, data, static_cast<std::uint8_t>(shown.letters));
}

namespace {

// The four columns cs:3779 tests on a row, each with its bounds on the column on screen.
void front_tiles_in_row(State& s, const ProgramData& data, const ProgramData& tiles, MapView map, std::uint16_t at, std::int8_t col) {
    const auto draw_if_front = [&](std::uint16_t place) {
        const std::uint8_t tile = map.at(place);
        if ((data.byte(wrap16(0x805e + tile)) & 0x40) != 0) draw_front_tile(s, data, tiles, s.video->vram, place, tile);
    };
    if (col >= 2) draw_if_front(wrap16(at - 2));
    if (col >= 1) draw_if_front(wrap16(at - 1));
    if (col >= 0 && col < 0x14) draw_if_front(at);
    if (col < 0x13 && col >= -1) draw_if_front(wrap16(at + 1));
}

// Where cs:3779 starts the front tiles over a sprite: its record's tile column, the lowest row it takes and how many up from it.
struct Foot {
    int col;
    int row;
    int rows;
};

// Whether a sprite the game drew reaches past the view, where cs:3779 draws nothing over it.
bool crosses_view_edge(const ProgramData& data, const core::SceneOp& op) {
    const auto index = static_cast<std::uint16_t>(op.frame * 2);
    const int width = data.byte(wrap16(0x7190 + index));
    const int height = data.byte(wrap16(0x7191 + index));
    return op.left < 0 || op.left + width > core::IndexedFrame::kWidth || op.bottom - height < 0 || op.bottom > kViewRows;
}

std::vector<Foot> margin_feet(const ProgramData& data, const core::PageScene& page) {
    std::vector<Foot> feet;
    for (const core::SceneOp& op : page.ops) {
        if (op.kind != core::SceneOp::Kind::Sprite || !op.in_world || !(op.margin || crosses_view_edge(data, op))) continue;
        const auto y = static_cast<std::uint16_t>(op.world_y);
        const int above = as_signed(core::sar4(y)) - 1;
        const bool between = (y & 0xf) != 0;
        feet.push_back({as_signed(core::sar4(static_cast<std::uint16_t>(op.world_x))), between ? above + 1 : above, between ? 4 : 3});
    }
    return feet;
}

// Whether a tile at a place in the map touches the view, by the camera.
bool touches_view(const State& s, int col, int row) {
    const int x = (col - s.camera_col) * 16;
    const int y = (row - s.camera_row) * 16 - s.fine_y;
    return x + 16 > 0 && x < core::IndexedFrame::kWidth && y + 16 > 0 && y < kViewRows;
}

void note_margin_front(State& s, std::uint16_t place, std::uint8_t tile) {
    core::SceneOp op;
    op.kind = core::SceneOp::Kind::Front;
    op.margin = true;
    op.map_position = place;
    op.map_byte = tile;
    op.camera_col = s.camera_col;
    op.camera_row = s.camera_row;
    op.fine_y = s.fine_y;
    s.video->scene.add(op);
}

// Enhanced's wider picture: each sprite in its margin, which the game didn't draw, and each it drew across the view's edge, gets the
// front tiles cs:3779 would draw over it in the view, from the same rows and columns. They're notes for the picture alone, the page
// untouched, and none touches the view.
void cover_margin_sprites(State& s, const ProgramData& data, MapView map) {
    const core::SpawnView& v = s.picture_view;
    if (s.video == nullptr || (v.left == 0 && v.right == 0 && v.up == 0 && v.down == 0)) return;
    core::Scene& scene = s.video->scene;
    if (!scene.pages[scene.drawing].begun) return;
    std::vector<std::uint16_t> covered;
    for (const Foot& f : margin_feet(data, scene.pages[scene.drawing])) {
        for (int row = std::min(f.row, 0xff); row >= std::max(f.row - f.rows + 1, 0); --row) {  // cs:3779's order, up
            for (int col = std::max(f.col - 2, 0); col <= std::min(f.col + 1, 0xff); ++col) {
                const auto place = static_cast<std::uint16_t>(row << 8 | col);
                const std::uint8_t tile = map.at(place);
                if ((data.byte(wrap16(0x805e + tile)) & 0x40) == 0 || touches_view(s, col, row)) continue;
                if (std::find(covered.begin(), covered.end(), place) != covered.end()) continue;
                covered.push_back(place);
                note_margin_front(s, place, tile);
            }
        }
    }
}

// cs:3721's own pass: over the sprites it drew.
void front_over_drawn(State& s, const ProgramData& data, MapView map) {
    if (s.video == nullptr || (s.view_tile_flags & 0x40) == 0) return;
    const ProgramData tiles(s.video->front_tiles.data());
    for (std::uint16_t slot = 0x4f0a; slot < 0x5732; slot = wrap16(slot + 0x12)) {
        const SlotPlace place = slot_place(s, slot);
        if (place.frame == 0xffff || (place.frame & 0x2000) == 0) continue;
        const auto above = wrap16(core::sar4(place.y) - 1);
        auto at = wrap16(core::sar4(place.x) + static_cast<std::uint16_t>(above << 8 | above >> 8));
        auto row = static_cast<std::uint8_t>((at >> 8) - s.camera_row);
        const auto col = static_cast<std::int8_t>(static_cast<std::uint8_t>(at) - s.camera_col);
        int rows = 3;
        if ((place.y & 0xf) != 0) {
            at = wrap16(at + 0x100);
            ++row;
            ++rows;
        }
        for (; rows > 0; --rows, at = wrap16(at - 0x100)) {
            if (row >= 0xb) continue;
            --row;
            front_tiles_in_row(s, data, tiles, map, at, col);
        }
    }
}

}  // namespace

void draw_front_over_sprites(State& s, const ProgramData& data, MapView map) {
    front_over_drawn(s, data, map);
    cover_margin_sprites(s, data, map);
}

}  // namespace systems
