// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "core/word.hpp"
#include "systems/entities.hpp"

namespace systems {
namespace {

using core::as_signed;
using core::MapView;
using core::ProgramData;
using core::Records;
using core::State;
using core::wrap16;
using namespace entity;

constexpr int kMovingPickups = 0x20;
constexpr std::uint16_t kVx = 6, kVy = 0xe, kFade = 0x11;

// The kinds that land and rest early, at cs:6168.
bool settles_soon(std::uint16_t kind) { return kind == 0x136 || kind == 0x134 || kind == 0x12c || kind == 0x132; }

void bounce_off_floor(Records& r, std::uint16_t p) {
    const std::uint16_t vy = r.w(wrap16(p + kVy));
    r.set_w(wrap16(p + kVy), wrap16(as_signed(wrap16(-vy)) >> 1));
    const std::uint16_t vx = r.w(wrap16(p + kVx));
    const auto slower = wrap16(vx + (as_signed(vx) < 0 ? 8 : -8));
    r.set_w(wrap16(p + kVx), (slower >> 8) == (vx >> 8) ? slower : std::uint16_t{0});
}

// cs:618d: against the map.
void hit_map(Records& r, const ProgramData& data, MapView map, std::uint16_t p, int fall) {
    const auto col = static_cast<std::uint8_t>(core::sar4(r.w(p)));
    const auto row = static_cast<std::uint8_t>(core::sar4(r.w(wrap16(p + kY))));
    const auto at = static_cast<std::uint16_t>(row << 8 | col);
    if (fall > 0) {
        if (data.byte(wrap16(0x7f5e + map.at(at))) != 0) bounce_off_floor(r, p);
        return;
    }
    if (data.byte(wrap16(0x7e5e + map.at(wrap16(at - 0x100)))) != 0) {
        const auto vx = wrap16(-r.w(wrap16(p + kVx)));
        r.set_w(wrap16(p + kVx), vx);
        r.set_w(p, wrap16(r.w(p) + core::sar4(vx)));
    }
}

// cs:61e3: spinning, on alternate frames.
void spin(Records& r, const State& s, std::uint16_t p) {
    if ((s.frame_count & 1) != 0 || r.w(wrap16(p + kVx)) == 0) return;
    const std::uint16_t frame = r.w(wrap16(p + kFrame));
    const std::uint16_t plain = frame & 0x1fff;
    if (plain < 0x49) {
        r.set_w(wrap16(p + kFrame), wrap16(frame + 1));
    } else if (plain == 0x49) {
        r.set_w(wrap16(p + kFrame), 0x46);
    }
}

void move_pickup(Records& r, const State& s, const ProgramData& data, MapView map, std::uint16_t p) {
    const auto vx = r.w(wrap16(p + kVx));
    const auto x = wrap16(r.w(p) + core::sar4(vx));
    r.set_w(p, x);
    if ((x & 0x8000) != 0) {
        r.set_w(p, 0);
        r.set_w(wrap16(p + kVx), wrap16(-vx));
    }
    if (r.w(p) >= 0x1000) r.set_w(wrap16(p + kVx), wrap16(-r.w(wrap16(p + kVx))));
    const std::uint16_t vy = r.w(wrap16(p + kVy));
    const int fall = core::sar4(vy);
    r.set_w(wrap16(p + kY), wrap16(r.w(wrap16(p + kY)) + fall));
    const int faster = as_signed(wrap16(vy + 9));
    if (faster < 0x100) r.set_w(wrap16(p + kVy), wrap16(faster));
    const std::uint16_t kind = r.w(wrap16(p + kFrame)) & 0x1fff;
    if (settles_soon(kind)) {
        if (as_signed(r.w(wrap16(p + kAnim))) > 0x32) r.set_w(wrap16(p + kAnim), 0x32);
        return;
    }
    if (kind == 0xe5) return;
    hit_map(r, data, map, p, fall);
    spin(r, s, p);
}

}  // namespace

void run_pickups(State& s, const ProgramData& data, MapView map) {
    Records& r = s.records;
    for (int i = 0; i < kMovingPickups; ++i) {
        const auto p = static_cast<std::uint16_t>(kPickups + i * kStride);
        if (r.w(wrap16(p + kFrame)) == kNone) continue;
        const auto life = wrap16(r.w(wrap16(p + kAnim)) - 1);
        r.set_w(wrap16(p + kAnim), life);
        if (life == 0) {
            r.set_b(wrap16(p + kFade), 0xf);
        } else if (as_signed(life) < 0) {
            if (r.b(wrap16(p + kFade)) == 0) r.set_w(wrap16(p + kFrame), kNone);
        } else {
            move_pickup(r, s, data, map, p);
        }
    }
}

// cs:6210: thrown weapons fly until they leave the screen, by ds:79ec's rule for their kind.
void run_thrown(State& s, const ProgramData& data) {
    Records& r = s.records;
    for (int i = 0; i < kThrownCount; ++i) {
        const auto slot = static_cast<std::uint16_t>(kThrownSlots + i * kStride);
        if (r.w(wrap16(slot + kFrame)) == kNone) continue;
        if ((r.b(wrap16(slot + kFlags)) & 0x20) == 0) {
            r.set_w(wrap16(slot + kFrame), kNone);
            continue;
        }
        r.set_w(slot, wrap16(r.w(slot) + core::sar4(r.w(wrap16(slot + kThrownSpeedX)))));
        r.set_w(wrap16(slot + kY), wrap16(r.w(wrap16(slot + kY)) + core::sar4(r.w(wrap16(slot + kThrownSpeedY)))));
        std::uint16_t at = r.w(wrap16(slot + kAnim));
        std::uint16_t frame = data.word(at);
        if (core::as_signed(frame) < 0) {
            at = wrap16(at + frame);
            frame = data.word(at);
        }
        r.set_w(wrap16(slot + kAnim), wrap16(at + 2));
        frame |= static_cast<std::uint16_t>((r.b(wrap16(slot + 7)) & 0x80) << 8);
        r.set_w(wrap16(slot + kFrame), frame);
        const std::uint16_t speed = r.w(wrap16(slot + kThrownSpeedY));
        r.set_w(wrap16(slot + kThrownSpeedY), wrap16(speed + (r.b(wrap16(slot + kThrownKind)) == 0 ? 0x20 : -0x10)));
    }
}

void run_effects(State& s) {
    Records& r = s.records;
    for (int i = 0; i < kEffectCount; ++i) {
        const auto e = static_cast<std::uint16_t>(kEffects + i * kStride);
        if (r.w(wrap16(e + kFrame)) == kNone) continue;
        r.set_w(wrap16(e + kY), wrap16(r.w(wrap16(e + kY)) - 1));
        const auto life = wrap16(r.w(wrap16(e + kAnim)) - 1);
        r.set_w(wrap16(e + kAnim), life);
        if (life == 0) r.set_w(wrap16(e + kFrame), kNone);
    }
}

void list_bonuses(State& s) {
    Records& r = s.records;
    std::uint16_t out = 0x52e8;
    int room = 0x14;
    for (int i = 0; i < 0x46; ++i) {
        const auto b = static_cast<std::uint16_t>(0x8f1d + i * 7);
        if (r.w(wrap16(b + 4)) == kNone) continue;
        const std::uint16_t col = wrap16(core::sar4(r.w(b)));
        if (col < s.camera_col || as_signed(wrap16(col - s.camera_col)) > 0x16) continue;
        const std::uint16_t row = wrap16(core::sar4(r.w(wrap16(b + 2))));
        if (row < s.camera_row || as_signed(wrap16(row - s.camera_row)) > 0x2b) continue;
        r.set_w(out, r.w(b));
        int bob = 0;
        if ((s.frame_count & 1) == 0) {
            bob = static_cast<std::int8_t>(r.b(wrap16(b + 6))) + 1;
            if (bob >= 4) bob = 1 - bob;
            r.set_b(wrap16(b + 6), static_cast<std::uint8_t>(bob));
        }
        const auto y = wrap16(r.w(wrap16(b + 2)) + bob);
        r.set_w(wrap16(b + 2), y);
        r.set_w(wrap16(out + 2), y);
        r.set_w(wrap16(out + 4), r.w(wrap16(b + 4)));
        r.set_w(wrap16(out + 9), b);
        out = wrap16(out + kStride);
        if (--room == 0) return;
    }
    for (; room > 0; --room) {
        r.set_w(wrap16(out + 4), kNone);
        out = wrap16(out + kStride);
    }
}

}  // namespace systems
