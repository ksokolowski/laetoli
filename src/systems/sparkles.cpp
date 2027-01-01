// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "systems/sparkles.hpp"

#include <cstdint>
#include <limits>

#include "core/video.hpp"
#include "core/word.hpp"
#include "systems/entities.hpp"

namespace systems {
namespace {

using core::Records;
using core::State;
using core::wrap16;

constexpr std::uint16_t kSparkles = 0x6ea9, kSparklesEnd = 0x6f49, kFree = 0x55aa;
constexpr std::uint16_t kY = 2, kSpeedX = 4, kSpeedY = 5, kWait = 6, kFleeing = 7;
constexpr std::uint16_t kAimX = 0x6bc0, kAimY = 0x6bc1;
constexpr int kFixedBits = 3;
constexpr int kAboveThePlayer = 0x20;
constexpr int kFastest = 0x20;
constexpr std::uint16_t kViewHeight = 0xb0, kViewWidth = 0x140;
constexpr int kRowBytes = 0x28;

std::uint16_t field(std::uint16_t sparkle, std::uint16_t offset) { return wrap16(sparkle + offset); }
int whole(std::uint16_t fixed) { return core::as_signed(fixed) >> kFixedBits; }

// How far it heads along one axis: towards the player, or away once it's been told to flee.
std::uint8_t aim(Records& r, std::uint16_t sparkle, int from, std::uint16_t player) {
    auto al = static_cast<std::uint8_t>(scatter_random(r) & 0xf);
    if (core::as_signed(player) < from) al = static_cast<std::uint8_t>(-al);
    if ((r.b(field(sparkle, kFleeing)) & 7) != 0) al = static_cast<std::uint8_t>(-al);
    return al;
}

// Up and down in proportion to across, limited.
std::uint8_t speed_y_for(std::uint8_t aim_x, std::uint8_t aim_y) {
    int speed = 2;
    if (aim_x != 0) {
        const int across = core::signed_byte(aim_x);
        const int down = core::signed_byte(aim_y);
        speed = ((down < 0 ? -down : down) << kFixedBits) / (across < 0 ? -across : across);
        if (speed > kFastest) speed = kFastest;
    }
    return static_cast<std::uint8_t>(core::signed_byte(aim_y) < 0 ? -speed : speed);
}

void pick_direction(State& s, std::uint16_t sparkle) {
    Records& r = s.records;
    r.set_b(field(sparkle, kWait), static_cast<std::uint8_t>((s.rng.next() & 7) + 3));
    const std::uint8_t aim_x = aim(r, sparkle, whole(r.w(sparkle)), s.player_x);
    r.set_b(kAimX, aim_x);
    const std::uint8_t aim_y = aim(r, sparkle, whole(r.w(field(sparkle, kY))) + kAboveThePlayer, s.player_y);
    r.set_b(kAimY, aim_y);
    auto speed_x = static_cast<std::uint8_t>(s.rng.next() & 0x1f);
    if (core::signed_byte(aim_x) < 0) speed_x = static_cast<std::uint8_t>(-speed_x);
    r.set_b(field(sparkle, kSpeedX), speed_x);
    r.set_b(field(sparkle, kSpeedY), speed_y_for(aim_x, aim_y));
    if ((s.frame_count & 0xf) == 0 && (r.b(field(sparkle, kFleeing)) & 7) != 0) r.set_b(field(sparkle, kFleeing), static_cast<std::uint8_t>(r.b(field(sparkle, kFleeing)) - 1));
}

void move(Records& r, std::uint16_t sparkle) {
    const int moved = core::as_signed(r.w(sparkle)) + core::signed_byte(r.b(field(sparkle, kSpeedX)));
    if (moved >= std::numeric_limits<std::int16_t>::min() && moved <= std::numeric_limits<std::int16_t>::max()) r.set_w(sparkle, static_cast<std::uint16_t>(moved));
    r.set_w(field(sparkle, kY), wrap16(r.w(field(sparkle, kY)) + core::signed_byte(r.b(field(sparkle, kSpeedY)))));
}

// Odd waits light every plane. Even ones leave the first alone, which cs:54ab does with the card's set/reset.
void draw(State& s, std::uint16_t sparkle) {
    if (s.video == nullptr) return;
    const Records& r = s.records;
    const auto y = static_cast<std::uint16_t>(whole(r.w(field(sparkle, kY))) - s.camera_row * 16);
    if (y >= kViewHeight) return;
    const auto x = static_cast<std::uint16_t>(whole(r.w(sparkle)) - s.camera_col * 16);
    if (x >= kViewWidth) return;
    const auto at = static_cast<std::uint16_t>(s.back_page + y * kRowBytes + (x >> 3));
    const auto bit = static_cast<std::uint8_t>(0x80 >> (x & 7));
    const int first_plane = (r.b(field(sparkle, kWait)) & 1) != 0 ? 0 : 1;
    core::SceneOp op;
    op.kind = core::SceneOp::Kind::Pixels;
    op.at = at;
    op.bits = bit;
    op.planes = static_cast<std::uint8_t>(0xf & (0xf << first_plane));
    s.video->scene.add(op);
    for (int plane = first_plane; plane < core::Planar::kPlanes; ++plane) s.video->vram.at(plane, at) |= bit;
}

}  // namespace

void start_sparkle(State& s) {
    Records& r = s.records;
    for (std::uint16_t sparkle = kSparkles; sparkle < kSparklesEnd; sparkle = wrap16(sparkle + 8)) {
        if (r.w(sparkle) != kFree) continue;
        r.set_w(sparkle, static_cast<std::uint16_t>(s.player_x << kFixedBits));
        r.set_w(field(sparkle, kY), static_cast<std::uint16_t>(s.player_y << kFixedBits));
        r.set_b(field(sparkle, kSpeedX), 0);
        r.set_b(field(sparkle, kSpeedY), 0);
        r.set_b(field(sparkle, kFleeing), 0);
        return;
    }
}

bool any_sparkle(const State& s) {
    for (std::uint16_t sparkle = kSparkles; sparkle < kSparklesEnd; sparkle = wrap16(sparkle + 8)) {
        if (s.records.w(sparkle) != kFree) return true;
    }
    return false;
}

void run_sparkles(State& s) {
    Records& r = s.records;
    for (std::uint16_t sparkle = kSparkles; sparkle < kSparklesEnd; sparkle = wrap16(sparkle + 8)) {
        if (r.w(sparkle) == kFree) continue;
        const auto wait = static_cast<std::uint8_t>(r.b(field(sparkle, kWait)) - 1);
        r.set_b(field(sparkle, kWait), wait);
        if ((wait & 0x80) != 0) pick_direction(s, sparkle);
        move(r, sparkle);
        draw(s, sparkle);
    }
}

}  // namespace systems
