// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "systems/sprites.hpp"

#include <array>

#include "core/video.hpp"
#include "core/word.hpp"
#include "systems/draw_frame.hpp"
#include "systems/draw_tiles.hpp"

namespace systems {
namespace {

using core::as_signed;
using core::MapView;
using core::ProgramData;
using core::Records;
using core::State;
using core::wrap16;

constexpr std::uint16_t kLastSlot = 0x5720, kWeaponSlot = 0x4f0a, kPlayerSlot = 0x4f1c, kTrailSlots = 0x4f76, kStride = 0x12;
constexpr std::uint16_t kVisible = 0x2000, kHit = 0x4000, kFlip = 0x8000;
constexpr std::uint16_t kWidths = 0x7190, kHotX = 0x752a, kHotY = 0x752b;

// Most slots are bytes in the records. These few have names of their own.
struct Slot {
    State& s;
    std::uint16_t at;

    core::TrailEntry* trail() const {
        if (at < kTrailSlots || at >= kTrailSlots + 5 * kStride) return nullptr;
        return &s.trail[(at - kTrailSlots) / kStride];
    }
    std::uint16_t x() const {
        if (at == kWeaponSlot) return s.weapon_x;
        if (at == kPlayerSlot) return s.player_x;
        if (const auto* t = trail()) return t->x;
        return s.records.w(at);
    }
    std::uint16_t y() const {
        if (at == kWeaponSlot) return s.weapon_y;
        if (at == kPlayerSlot) return s.player_y;
        if (const auto* t = trail()) return t->y;
        return s.records.w(wrap16(at + 2));
    }
    std::uint16_t frame() const {
        if (at == kWeaponSlot) return s.weapon_frame;
        if (at == kPlayerSlot) return s.sprite_frame;
        if (const auto* t = trail()) return t->kind;
        return s.records.w(wrap16(at + 4));
    }
    void set_frame(std::uint16_t v) const {
        if (at == kWeaponSlot) {
            s.weapon_frame = v;
        } else if (at == kPlayerSlot) {
            s.sprite_frame = v;
        } else if (auto* t = trail()) {
            t->kind = v;
        } else {
            s.records.set_w(wrap16(at + 4), v);
        }
    }
    std::uint8_t run_down_timer() const {
        if (at == kWeaponSlot) return s.move_input_copy = core::saturating_dec(s.move_input_copy);
        if (at == kPlayerSlot) return s.move_override = core::saturating_dec(s.move_override);
        const auto timer = core::saturating_dec(s.records.b(wrap16(at + 0x11)));
        s.records.set_b(wrap16(at + 0x11), timer);
        return timer;
    }
};

struct OnScreen {
    bool visible;
    int left;
    int bottom;
    bool in_world;  // false for the one frame placed on the screen, not by the camera
};

// cs:2779 to cs:27f8's sums: where a frame hanging from x, y falls on the page, whether or not any of it is in the view.
struct Placed {
    int left;
    int bottom;
    int width;
    int height;
    bool in_world;
};

Placed place_of(const State& s, const ProgramData& data, std::uint16_t x, std::uint16_t y, std::uint16_t frame) {
    const auto index = static_cast<std::uint16_t>((frame & 0x1fff) * 2);
    const std::uint8_t width = data.byte(wrap16(kWidths + index));
    const std::uint8_t height = data.byte(wrap16(kWidths + index + 1));
    auto hot = data.byte(wrap16(kHotX + index));
    if ((frame & kFlip) != 0) hot = static_cast<std::uint8_t>(width - hot);
    const int left = as_signed(wrap16(as_signed(x) - core::signed_byte(hot)));
    const int hot_y = core::signed_byte(data.byte(wrap16(kHotY + index)));
    if (index == 0x26a) return {left, as_signed(wrap16(as_signed(y) + hot_y)), width, height, false};
    return {as_signed(wrap16(left - (s.camera_col << 4))), as_signed(wrap16(as_signed(y) + hot_y + as_signed(s.shake) - ((s.camera_row << 4) + s.fine_y))),
            width, height, true};
}

// cs:2779 to cs:27f8: where it falls on screen, if any of it does.
OnScreen place_on_screen(const Placed& p) {
    if (p.in_world && (p.left >= 0x140 || as_signed(wrap16(p.left + p.width)) < 0 || p.bottom <= 0)) return {false, 0, 0, true};
    return {p.bottom - p.height < 0xb0, p.left, p.bottom, p.in_world};
}

// Enhanced's wider picture. A sprite the game doesn't draw, wholly past the view, is noted for the picture if it's within the tiles the
// picture adds and a few more, so nothing in the margin is missing that the game has. The game's state doesn't change.
bool picture_wider(const State& s) {
    const core::SpawnView& v = s.picture_view;
    return v.left != 0 || v.right != 0 || v.up != 0 || v.down != 0;
}

void note_in_margin(State& s, const Placed& p, const SpriteDraw& sprite) {
    constexpr int kPast = 3 * 16;  // the spawn trigger's two tiles past the view, and one for the picture's part of a tile
    const core::SpawnView& v = s.picture_view;
    if (s.video == nullptr || !p.in_world || place_on_screen(p).visible) return;
    const int top = p.bottom - p.height;
    if (p.left + p.width <= -kPast - v.left * 16 || p.left >= 0x140 + kPast + v.right * 16) return;
    if (p.bottom <= -kPast - v.up * 16 || top >= 0xb0 + kPast + v.down * 16) return;
    note_margin_sprite(*s.video, sprite);
}

SpriteDraw margin_draw(const Placed& p, std::uint16_t frame, std::uint16_t record, std::uint16_t x, std::uint16_t y, SpriteLook look = SpriteLook::Normal) {
    return {static_cast<std::uint16_t>(frame & 0x1fff), (frame & kFlip) != 0, p.left, p.bottom, look, record, true, as_signed(x), as_signed(y)};
}

// Whether a list of sprite slots, as cs:6114 and cs:4907 fill them, holds the record at `record`.
bool listed(const Records& r, std::uint16_t first, int count, std::uint16_t record) {
    for (int i = 0; i < count; ++i) {
        const auto out = static_cast<std::uint16_t>(first + i * kStride);
        if (r.w(wrap16(out + 4)) != 0xffff && r.w(wrap16(out + 9)) == record) return true;
    }
    return false;
}

// The bonuses (ds:8f1d) and platforms (ds:9107) the game didn't list for drawing, being too far from the camera: in the margin, as the
// game would draw them.
constexpr std::uint16_t kBonuses = 0x8f1d, kBonusList = 0x52e8, kPlatformList = 0x5570, kFirstPlatform = 0x9107;
constexpr int kBonusCount = 0x46, kBonusListed = 0x14, kPlatformListed = 7, kBonusBytes = 7, kPlatformBytes = 0xf;

void note_unlisted_bonuses(State& s, const ProgramData& data) {
    const Records& r = s.records;
    const bool steps_on = (s.frame_count & 1) == 0;  // every other page, as the game's does
    for (int i = 0; i < kBonusCount; ++i) {
        const auto b = static_cast<std::uint16_t>(kBonuses + i * kBonusBytes);
        const std::uint16_t frame = r.w(wrap16(b + 4));
        std::uint8_t& steps = s.margin_bob[static_cast<std::size_t>(i)];
        if (frame == 0xffff || listed(r, kBonusList, kBonusListed, b)) {
            steps = 0;
            continue;
        }
        if (steps_on) steps = static_cast<std::uint8_t>((steps + 1) % kBobSteps);
        const std::uint16_t x = r.w(b);
        const std::uint16_t y = wrap16(r.w(wrap16(b + 2)) + margin_bob_offset(r.b(wrap16(b + 6)), steps));
        const Placed p = place_of(s, data, x, y, frame);
        note_in_margin(s, p, margin_draw(p, frame, b, x, y));
    }
}

// A platform not carrying the player is drawn two pixels up (cs:4907).
void note_unlisted_platforms(State& s, const ProgramData& data) {
    for (std::size_t i = 0; i < s.platforms.size(); ++i) {
        const core::Platform& platform = s.platforms[i];
        const std::uint16_t frame = platform.word(4);
        const auto record = static_cast<std::uint16_t>(kFirstPlatform + i * kPlatformBytes);
        if (frame == 0xffff || listed(s.records, kPlatformList, kPlatformListed, record)) continue;
        const auto y = wrap16(platform.word(2) - 2);
        const Placed p = place_of(s, data, platform.word(0), y, frame);
        note_in_margin(s, p, margin_draw(p, frame, record, platform.word(0), y));
    }
}

SpriteLook look_of(const State& s, std::uint8_t timer, std::uint16_t frame) {
    if (timer != 0 && (s.frame_count & 3) != 0) return SpriteLook::Silhouette;
    return (frame & kHit) != 0 ? SpriteLook::Flash : SpriteLook::Normal;
}

// A cheat's mark: the player in colour 15 on every other page, while the blink lasts.
bool cheat_blink(State& s) {
    if (s.cheat.blink_left == 0) return false;
    return (--s.cheat.blink_left & 1) != 0;
}

// cs:4bda on
void draw_chain_link(State& s, std::uint16_t x, std::uint16_t y) {
    const auto row = wrap16(y - core::signed_byte(s.fine_y) - (s.camera_row << 4));
    const auto col = wrap16(x - (s.camera_col << 4));
    if (row >= 0xb0 || col >= 0x140) return;
    or_view_byte(*s.video, wrap16(s.back_page + (row & 0xff) * 0x28 + (col >> 3)), static_cast<std::uint8_t>(0x80 >> (col & 7)));
}

}  // namespace

int margin_bob_offset(std::uint8_t count, int steps) {
    // The count at ds:8f1d+6 goes 1, 2, 3, -3, -2, -1, 0 and is added to y each time: so y is this far below its rest at each.
    constexpr std::array<int, kBobSteps> kBelow{0, 1, 3, 6, 3, 1, 0};
    const int signed_count = core::signed_byte(count);
    if (signed_count < -3 || signed_count > 3) return 0;
    const int at = signed_count >= 0 ? signed_count : kBobSteps + signed_count;
    return kBelow[static_cast<std::size_t>((at + steps) % kBobSteps)] - kBelow[static_cast<std::size_t>(at)];
}

SlotPlace slot_place(State& s, std::uint16_t at) {
    const Slot slot{s, at};
    return {slot.x(), slot.y(), slot.frame()};
}

void clear_sprites_after_player(State& s) {
    for (int i = 1; i <= 0x73; ++i) Slot{s, static_cast<std::uint16_t>(kPlayerSlot + i * kStride)}.set_frame(0xffff);
}

void mark_sprites(State& s, const ProgramData& data) {
    s.frame_count = wrap16(s.frame_count + 1);
    const bool wider = picture_wider(s);
    if (wider) {
        note_unlisted_bonuses(s, data);
        note_unlisted_platforms(s, data);
    }
    for (std::uint16_t at = kLastSlot; at >= kWeaponSlot; at = wrap16(at - kStride)) {
        s.records.set_w(0x2dee, at);
        const Slot slot{s, at};
        const std::uint16_t frame = slot.frame();
        if (frame == 0xffff) continue;
        const auto cleared = static_cast<std::uint16_t>(frame & ~kVisible);
        slot.set_frame(cleared);
        const std::uint8_t timer = slot.run_down_timer();
        const bool white = at == kPlayerSlot && cheat_blink(s);
        const Placed placed = place_of(s, data, slot.x(), slot.y(), cleared);
        const OnScreen place = place_on_screen(placed);
        if (!place.visible) {
            const SpriteDraw unseen = margin_draw(placed, cleared, at, slot.x(), slot.y(), white ? SpriteLook::Flash : look_of(s, timer, cleared));
            if (s.video != nullptr && s.video->scene.keeping_sprites) note_margin_sprite(*s.video, unseen);
            else if (wider) note_in_margin(s, placed, unseen);
            continue;
        }
        slot.set_frame(static_cast<std::uint16_t>((cleared | kVisible) & ~kHit));
        if (s.video != nullptr) {
            draw_sprite(*s.video, data, s.back_page,
                        {static_cast<std::uint16_t>(cleared & 0x1fff), (cleared & kFlip) != 0, place.left, place.bottom, white ? SpriteLook::Flash : look_of(s, timer, cleared), at, place.in_world, as_signed(slot.x()), as_signed(slot.y())});
        }
    }
}

void animate_tiles(State& s, const ProgramData& data, MapView map) {
    Records& r = s.records;
    if (s.tiles_animate == 0) return;
    r.set_b(0x6bd4, static_cast<std::uint8_t>(r.b(0x6bd4) + 1));
    if ((r.b(0x6bd4) & (s.wind < 0x14 ? 3 : 1)) != 0) return;
    std::uint16_t step = wrap16(r.w(0x6bc2) + 0x100);
    if (step == 0x6988) step = wrap16(step - 0x300);
    r.set_w(0x6bc2, step);
    s.view_tile_flags = 0;
    s.tiles_animate = 0;
    auto at = static_cast<std::uint16_t>((s.camera_row & 0xff) << 8 | (s.camera_col & 0xff));
    std::uint16_t place = s.scroll_base;
    for (int row = 0; row < 0xb; ++row) {
        std::uint16_t wrap_col = s.camera_wrap_col;
        for (int col = 0; col < 0x14; ++col) {
            const std::uint8_t tile = map.at(at);
            s.view_tile_flags |= data.byte(wrap16(0x805e + tile));
            if (data.byte(wrap16(0x6988 + tile)) != 0) {
                s.tiles_animate = 1;
                if (place >= 0x5d40) place = wrap16(place - 0x1e00);
                if (s.video != nullptr) draw_map_tile(s, data, s.video->vram, data.byte(wrap16(step + tile)), place);
            }
            if (++wrap_col >= 0x14) {
                place = wrap16(place - 0x28);
                wrap_col = 0;
            }
            place = wrap16(place + 2);
            at = wrap16(at + 1);
        }
        place = wrap16(place + 0x280);
        at = wrap16(at + 0xec);
    }
}

void redraw_view(State& s, const ProgramData& data, MapView map) {
    Records& r = s.records;
    if (s.scrolled == 0) {
        const bool col_same = s.redraw_marker == s.camera_col;
        s.redraw_marker = s.camera_col;
        bool row_same = false;
        if (col_same) {
            row_same = r.w(0x2de2) == s.camera_row;
            r.set_w(0x2de2, s.camera_row);
        }
        if ((col_same && row_same) || s.redraw_all == 0) return;
    }
    s.redraw_all = 0;
    s.scrolled = 0;
    s.view_tile_flags = 0;
    s.redraw_from = 0x7e80;
    auto at = static_cast<std::uint16_t>((s.camera_row & 0xff) << 8 | (s.camera_col & 0xff));
    std::uint16_t place = s.scroll_base;
    for (int row = 0; row < 0xc; ++row) {
        std::uint16_t wrap_col = s.camera_wrap_col;
        for (int col = 0; col < 0x14; ++col) {
            const std::uint8_t tile = map.at(at);
            s.view_tile_flags |= data.byte(wrap16(0x805e + tile));
            if (data.byte(wrap16(0x4df8 + tile)) >= 1) {
                s.redraw_all = 1;
                if (place >= 0x5d40) place = wrap16(place - 0x1e00);
                if (s.video != nullptr) draw_map_tile(s, data, s.video->vram, tile, place);
            }
            if (++wrap_col >= 0x14) {
                place = wrap16(place - 0x28);
                wrap_col = 0;
            }
            s.redraw_from = wrap16(s.redraw_from + 2);
            place = wrap16(place + 2);
            at = wrap16(at + 1);
        }
        s.redraw_from = wrap16(s.redraw_from + 0x258);
        place = wrap16(place + 0x280);
        at = wrap16(at + 0xec);
    }
}

void draw_chains(State& s, const ProgramData& data) {
    Records& r = s.records;
    for (int i = 0; i < 0x14; ++i) {
        const auto link = static_cast<std::uint16_t>(0x7de6 + i * 6);
        if (r.w(link) == 0xffff) continue;
        const std::uint8_t angle = r.b(wrap16(link + 4));
        const int length = core::signed_byte(r.b(wrap16(link + 5)));
        const int sine = core::signed_byte(data.byte(wrap16(0x6f90 + angle))) >> 2;
        const int cosine = core::signed_byte(data.byte(wrap16(0x7090 + angle))) >> 2;
        r.set_w(link, wrap16(r.w(link) + (static_cast<std::int16_t>(sine * length) >> 4)));
        r.set_w(wrap16(link + 2), wrap16(r.w(wrap16(link + 2)) + (static_cast<std::int16_t>(cosine * length) >> 4)));
        if (s.video != nullptr) draw_chain_link(s, r.w(link), r.w(wrap16(link + 2)));
        r.set_w(link, 0xffff);
    }
}

}  // namespace systems
