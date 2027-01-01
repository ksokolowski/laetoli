// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "systems/level_end.hpp"

#include "core/places.hpp"
#include "systems/level.hpp"
#include "core/timer.hpp"

#include <array>
#include <memory>

#include "core/video.hpp"
#include "core/word.hpp"
#include "systems/draw_frame.hpp"
#include "systems/draw_tiles.hpp"
#include "systems/frame.hpp"
#include "systems/player_motion.hpp"
#include "systems/sound.hpp"
#include "systems/sprites.hpp"
#include "systems/tile_layout.hpp"

namespace systems {
namespace {

using core::as_signed;
using core::Planar;
using core::ProgramData;
using core::Records;
using core::State;
using core::Video;
using core::wrap16;
using layout::kRowBytes;

constexpr std::uint16_t kFriendA = 0x4f2e, kFriendB = 0x4f40, kFriendC = 0x4f52;
constexpr std::uint16_t kFalling = 0x52e8, kStride = 0x12;
constexpr int kFallingCount = 0x14;
constexpr int kBonusKinds = 0x71;
constexpr std::uint16_t kBonusCounts = 0x6c12;
constexpr std::uint16_t kEdgeRows = 0x6b14, kEdgeColumns = 0x6a88;
constexpr std::uint16_t kWalkAnim = 0x7ba7, kSlideAnim = 0x7c6b, kTallyAnim = 0x7caf;

// cs:32de: a run of black pixels. Off the screen, nothing.
void black_run(Video& video, std::uint16_t page, std::uint16_t row, std::uint16_t x, std::uint16_t length) {
    if (x >= 0x140 || length > 0x140 || row >= 0xc8) return;
    auto at = wrap16(page + (row & 0xff) * kRowBytes + (x >> 3));
    video.scene.drawn_over(at);
    Planar& vram = video.vram;
    auto left = length;
    if ((x & 7) != 0 || length >= 8) {
        vram.and_all_planes(at, static_cast<std::uint8_t>(~(0xff >> (x & 7))));
        at = wrap16(at + 1);
        left = static_cast<std::uint16_t>(length + (x & 7));
        const int whole = left >> 3;
        for (int i = 1; i < whole; ++i) {
            vram.and_all_planes(at, 0);
            at = wrap16(at + 1);
        }
    }
    if ((left & 7) != 0) vram.and_all_planes(at, static_cast<std::uint8_t>(0xff >> (left & 7)));
}

// cs:520c
void clear_page(Video& video, std::uint16_t page) {
    video.scene.drawn_over(page);
    for (int i = 0; i < 0x1f40; ++i) video.vram.and_all_planes(wrap16(page + i), 0);
}

// cs:4780 and cs:47c0 share this shape: eleven rows, two bytes wide, plane after plane.
void draw_small(Video& video, const std::vector<std::uint8_t>& from, std::size_t start, std::uint16_t at) {
    video.scene.drawn_over(at);
    for (int plane = 0; plane < Planar::kPlanes; ++plane) {
        for (int row = 0; row < 0xb; ++row) {
            for (int i = 0; i < 2; ++i) {
                const std::size_t place = start + static_cast<std::size_t>(plane) * 0x16 + static_cast<std::size_t>(row * 2 + i);
                video.vram.at(plane, wrap16(at + row * kRowBytes + i)) = place < from.size() ? from[place] : std::uint8_t{0};
            }
        }
    }
}

constexpr int kPercent = 0x1a;

// A digit's from the fonts. The letters are sprites, of which the mask is passed over.
void draw_cell(Video& to, const Video& from, char says, std::uint16_t at) {
    if (says >= '0' && says <= '9') {
        draw_small(to, from.fonts, std::size_t{0x1c70} + static_cast<std::size_t>(says - '0') * 0x58, at);
        return;
    }
    const int letter = says == '%' ? kPercent : says - 'A';
    draw_small(to, from.sprites, from.sprite_at.at(std::size_t{0xf1} + static_cast<std::size_t>(letter)) + 0x16, at);
}

// On the page, and noted for whoever draws the summary's words again.
void put_cell(Video& video, char says, std::uint16_t at) {
    video.scene.tally.cells.push_back({at, says});
    draw_cell(video, video, says, at);
}

void draw_digit(Video& video, int digit, std::uint16_t at) { put_cell(video, static_cast<char>('0' + digit), at); }

void draw_letter(Video& video, int letter, std::uint16_t at) { put_cell(video, letter == kPercent ? '%' : static_cast<char>('A' + letter), at); }

// cs:5190: text ends with a dollar, and a space only moves on.
std::uint16_t draw_text(Video& video, const ProgramData& data, std::uint16_t text, std::uint16_t at) {
    for (;; text = wrap16(text + 1), at = wrap16(at + 2)) {
        const std::uint8_t c = data.byte(text);
        if (c == 0x24) return at;
        if (c != 0x20) draw_letter(video, c - 0x41, at);
    }
}

// cs:51a3: the score, and cs:5139: the share of the level's things found.
void draw_tally_text(State& s, const ProgramData& data) {
    Video& video = *s.video;
    const Records& r = s.records;
    video.scene.tally = {true, s.back_page, {}};
    draw_text(video, data, 0x7d8f, wrap16(s.back_page + 0x230));
    const auto score = score_digits(static_cast<std::uint32_t>(r.w(0x6c10)) << 16 | r.w(0x6c0e), data);
    auto at = wrap16(s.back_page + 0x23c);
    for (std::size_t i = 4; i < score.size(); ++i, at = wrap16(at + 2)) draw_digit(video, score[i], at);
    draw_digit(video, 0, at);

    draw_text(video, data, 0x7d7f, wrap16(s.back_page + 0x410));
    std::uint16_t share = 0x64;
    const std::uint16_t total = wrap16(r.w(0x2a74) + r.w(0x2a78));
    if (total != 0) share = static_cast<std::uint16_t>((wrap16(r.w(0x2a76) + r.w(0x2a7a)) & 0xff) * 0x64 / total);
    const auto digits = score_digits(share, data);
    std::size_t i = digits[7] == 0 ? 8 : 7;
    at = wrap16(s.back_page + 0x430);
    for (; i < digits.size(); ++i, at = wrap16(at + 2)) draw_digit(video, digits[i], at);
    draw_letter(video, 0x1a, at);
}

}  // namespace

core::IndexedFrame tally_text_alone(const Video& video) {
    auto scratch = std::make_unique<Video>();
    const core::TallyShown& tally = video.scene.tally;
    for (const core::TallyCell& cell : tally.cells) draw_cell(*scratch, video, cell.says, wrap16(cell.at - tally.page));
    return frame_from(scratch->vram, 0, core::IndexedFrame::kHeight);
}

namespace {

// cs:51f0: the third friend's frames.
void animate_friend(State& s) {
    if ((s.frame_count & 3) != 0) return;
    auto frame = static_cast<std::uint16_t>(wrap16((s.records.w(wrap16(kFriendC + 4)) & 0x1fff) + 1));
    if (frame >= 0x6e) frame = 0x68;
    s.records.set_w(wrap16(kFriendC + 4), frame);
}

void move_friends(Records& r, int by) {
    for (const std::uint16_t slot : {kFriendA, kFriendB, kFriendC}) r.set_w(slot, wrap16(r.w(slot) + by));
}

// cs:4d37: a step of 2 towards a place, or onto it. True if it moved.
bool step_towards(std::uint16_t& value, std::uint16_t target) {
    const auto gap = wrap16(value - target);
    if (gap < 2) {
        value = target;
        return false;
    }
    value = wrap16(value + ((gap & 0x8000) != 0 ? 2 : -2));
    return true;
}

// cs:4e5b: those falling. Returns how many there are. One that lands scores, and is gone.
int run_falling(State& s, const ProgramData& data) {
    Records& r = s.records;
    int falling = 0;
    for (int i = 0; i < kFallingCount; ++i) {
        const auto slot = static_cast<std::uint16_t>(kFalling + i * kStride);
        const std::uint16_t frame = r.w(wrap16(slot + 4));
        if (frame == 0xffff) continue;
        std::uint16_t speed = r.w(wrap16(slot + 0xe));
        if (speed < 0x80) {
            speed = wrap16(speed + 8);
            r.set_w(wrap16(slot + 0xe), speed);
        }
        const auto move = static_cast<std::uint16_t>(core::sar4(speed));
        const auto y = wrap16(r.w(wrap16(slot + 2)) + move);
        r.set_w(wrap16(slot + 2), y);
        ++falling;
        if (y < 0x91) continue;
        const auto kind = wrap16((frame & 0x1fff) - 0x6e);
        const std::uint8_t worth = data.byte(wrap16(0xa375 + kind));
        const std::uint32_t total = (static_cast<std::uint32_t>(r.w(0x6c10)) << 16 | r.w(0x6c0e)) + data.word(wrap16(0xa353 + worth * 2));
        r.set_w(0x6c0e, static_cast<std::uint16_t>(total));
        r.set_w(0x6c10, static_cast<std::uint16_t>(total >> 16));
        r.set_w(wrap16(slot + 4), 0xffff);
        play_sound(s, data, 8);
    }
    return falling;
}

// cs:4eba: sends the first kind still to count, if there's room. False if there are none left to send. The search looks as
// if it goes on from the last kind, but cs:51a3 leaves a screen offset in its register, so it starts again from the first.
bool send_next_bonus(State& s) {
    Records& r = s.records;
    for (std::uint16_t kind = 0; kind < kBonusKinds; ++kind) {
        if (r.b(wrap16(kBonusCounts + kind)) == 0) continue;
        for (int i = 0; i < kFallingCount; ++i) {
            const auto slot = static_cast<std::uint16_t>(kFalling + i * kStride);
            if (r.w(wrap16(slot + 4)) != 0xffff) continue;
            r.set_w(wrap16(slot + 4), wrap16(kind + 0x6e));
            r.set_w(slot, 0x9b);
            r.set_w(wrap16(slot + 2), 0);
            r.set_w(wrap16(slot + 0xe), 0);
            r.set_b(wrap16(kBonusCounts + kind), static_cast<std::uint8_t>(r.b(wrap16(kBonusCounts + kind)) - 1));
            return true;
        }
        return true;
    }
    return false;
}

}  // namespace

// cs:316f, up to its loop.
LevelEnd::LevelEnd(State& s, const ProgramData& data) : s_(s), data_(data) {
    Video& video = *s.video;
    video.scene.drawn_over(s.front_page);  // a copy of the other page, whose scene it doesn't take
    for (int i = 0; i < 0x1f40; ++i) video.vram.copy_all_planes(wrap16(s.front_page + i), wrap16(s.back_page + i));
    clear_sprites_after_player(s);
    centre_x_ = wrap16(s.player_x - (s.camera_col << 4));
    centre_y_ = wrap16(s.player_y - (s.camera_row << 4) - 0x10 - s.fine_y);
    const auto doubled = wrap16(centre_y_ * 2);
    first_row_ = doubled >= 0xf0 ? doubled : std::uint16_t{0xf0};
    circle_ = Circle{as_signed(centre_x_), as_signed(centre_y_), radius_ + shrink_};  // the page copied, a step before the first circle
}

// cs:31f4 to cs:32dd: from the circle's quarter, what's outside it goes black on both sides of its centre, row by row from the bottom.
void LevelEnd::close_step() {
    State& s = s_;
    Records& r = s.records;
    int edges = 0;
    int lowest = 0x7d0;
    for (int angle = 0; angle <= 0x40; ++angle) {
        const auto scaled = [&](std::uint16_t table) { return static_cast<std::int16_t>(data_.byte(wrap16(table + angle)) * radius_ & 0xffff) >> 6; };
        const int y = as_signed(wrap16(scaled(0x7090) + centre_y_));
        if (y >= lowest || y >= as_signed(first_row_)) continue;
        lowest = y;
        r.set_w(static_cast<std::uint16_t>(kEdgeRows + edges * 2), static_cast<std::uint16_t>(y));
        r.set_w(static_cast<std::uint16_t>(kEdgeColumns + edges * 2), wrap16(scaled(0x6f90) + centre_x_));
        ++edges;
    }
    std::uint16_t x = centre_x_;
    std::uint16_t row = first_row_;
    int edge = 0;
    while (row != 0) {
        // Past this circle's edges it reads the last, larger one's, which is how it can stop early.
        if (r.w(static_cast<std::uint16_t>(kEdgeRows + edge * 2)) == row) {
            if (--edges < 0) break;
            x = r.w(static_cast<std::uint16_t>(kEdgeColumns + edge * 2));
            ++edge;
        }
        const auto mirror_row = wrap16(centre_y_ * 2 - row);
        const auto right_length = wrap16(0x140 - x);
        const auto left_length = wrap16(centre_x_ * 2 - x);
        black_run(*s.video, s.back_page, row, x, right_length);
        black_run(*s.video, s.back_page, mirror_row, x, right_length);
        black_run(*s.video, s.back_page, mirror_row, 0, left_length);
        black_run(*s.video, s.back_page, row, 0, left_length);
        row = wrap16(row - 1);
    }
    if (++shrink_timer_ >= 0x14) {
        shrink_timer_ = 0;
        ++shrink_;
    }
    mark_sprites(s, data_);
    flip_pages(s);
    circle_ = Circle{as_signed(centre_x_), as_signed(centre_y_), radius_};
    run_palette_effect(s, data_);  // cs:32d0
    radius_ -= shrink_;
    if (radius_ <= 0) after_close();
}

// cs:4ce1: the view is gone, and the player's held on screen where they stood.
void LevelEnd::after_close() {
    State& s = s_;
    s.player_y = wrap16(s.player_y - (s.camera_row << 4));
    s.player_x = wrap16(s.player_x - (s.camera_col << 4));
    s.camera_col = 0;
    s.camera_row = 0;
    s.facing_word = 0;
    s.speed_x = 0;
    s.has_glider = 0;
    s.weapon_frame = 0xffff;
    s.anim_position = kWalkAnim;
    phase_ = Phase::WalkIn;
}

// What each frame of the tally does: its animation entry, a clean page, the text and the sprites, then the flip.
void LevelEnd::show_scene(bool with_friends) {
    State& s = s_;
    show_anim_entry(s, data_, s.anim_position);
    clear_page(*s.video, s.back_page);
    if (with_friends) animate_friend(s);
    draw_tally_text(s, data_);
    core::Scene& scene = s.video->scene;
    scene.kept_sprites.clear();
    scene.sprites_page = s.back_page;
    scene.keeping_sprites = true;
    mark_sprites(s, data_);
    scene.keeping_sprites = false;
    flip_pages(s);
}

// cs:4d37
void LevelEnd::walk_in_step() {
    State& s = s_;
    circle_.reset();
    const bool moved_x = step_towards(s.player_x, 0x3c);
    const bool moved_y = step_towards(s.player_y, 0xaf);
    show_scene(false);
    if (moved_x || moved_y) return;
    Records& r = s.records;
    const std::array<std::array<std::uint16_t, 3>, 3> friends{{{kFriendA, 0xaf, 0x64}, {kFriendB, 0x94, 0x62}, {kFriendC, 0x9b, 0x68}}};
    for (const auto& f : friends) {
        r.set_w(f[0], 0x168);
        r.set_w(wrap16(f[0] + 2), f[1]);
        r.set_w(wrap16(f[0] + 4), f[2]);
    }
    phase_ = Phase::Greet;
}

// cs:4dbe
void LevelEnd::greet_step() {
    State& s = s_;
    show_scene(true);
    move_friends(s.records, -3);
    if (s.records.w(kFriendA) > 0x9b) return;
    if (s.records.w(0x6c9e) == 0) {
        s.anim_position = kWalkAnim;
        phase_ = Phase::Leave;
        return;
    }
    s.anim_position = kSlideAnim;
    s.speed_x = 0x40;
    s.speed_x_shift = 2;
    phase_ = Phase::Slide;
}

// cs:4e06
void LevelEnd::slide_step() {
    State& s = s_;
    show_scene(true);
    slow_down(s);
    const auto move = static_cast<std::uint16_t>(core::sar4(s.speed_x));
    s.player_x = wrap16(s.player_x + move);
    if (move != 0) return;
    s.anim_position = kTallyAnim;
    phase_ = Phase::Tally;
}

// cs:4e3a
void LevelEnd::tally_step() {
    State& s = s_;
    show_scene(true);
    const int falling = run_falling(s, data_);
    if ((s.frame_count & 7) != 0) return;
    if (send_next_bonus(s) || falling != 0) return;
    s.anim_position = kWalkAnim;
    phase_ = Phase::Leave;
}

// cs:4f1a
void LevelEnd::leave_step() {
    State& s = s_;
    show_scene(true);
    move_friends(s.records, -2);
    s.player_x = wrap16(s.player_x + ((s.records.w(kFriendC) & 0x8000) != 0 ? 3 : 2));
    if (as_signed(s.records.w(kFriendA)) <= -0x34) phase_ = Phase::Over;
}

// cs:4f5e
static void on_to_the_next(core::Records& r) {
    r.set_b(core::place::kLevelNumber, static_cast<std::uint8_t>(r.b(core::place::kLevelNumber) + 1));
    clear_tally_counts(r);
}

bool LevelEnd::step() {
    // cs:32c8 and cs:4e4d flip and wait on the screen's retrace rather than the timer. As measured on the reference machine.
    constexpr double kCloseSeconds = 0.02696;
    constexpr double kTallySeconds = 0.0169;
    page_seconds_ = phase_ == Phase::Close ? kCloseSeconds : phase_ == Phase::Tally ? kTallySeconds : core::ticks_to_seconds(core::kTicksPerFrame);
    switch (phase_) {
        case Phase::Close: close_step(); break;
        case Phase::WalkIn: walk_in_step(); break;
        case Phase::Greet: greet_step(); break;
        case Phase::Slide: slide_step(); break;
        case Phase::Tally: tally_step(); break;
        case Phase::Leave: leave_step(); break;
        case Phase::Over:
            if (s_.demo_mode == 0) on_to_the_next(s_.records);
            return false;
    }
    return true;
}

}  // namespace systems
