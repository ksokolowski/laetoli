// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "core/word.hpp"
#include "systems/enemy.hpp"

namespace systems {
namespace {

using core::as_signed;
using core::wrap16;

constexpr std::uint16_t kAimX = 0x6bc0, kAimY = 0x6bc1;
constexpr std::uint16_t kDistanceLow = 0xa30e, kDistanceHigh = 0xa310;
constexpr std::uint16_t kCourseWait = 0x10, kRunX = 0xe, kRunY = 0xf, kFineX = 0x11, kFineY = 0x13;
constexpr std::uint8_t kOffScreenFrames = 0x9a;
constexpr std::uint32_t kScaredWithin = 0x2710, kVeryScaredWithin = 0xe10;
constexpr std::uint16_t kCloseRow = 0x30;

std::uint8_t negated(std::uint8_t v) { return static_cast<std::uint8_t>(-v); }
std::uint16_t unsigned_gap(std::uint16_t v) { return as_signed(v) < 0 ? wrap16(-v) : v; }

// cs:7a50
void face_player(const Enemy& e) { e.set_vx(as_signed(e.x()) > as_signed(e.s.player_x) ? entity::kNone : std::uint16_t{1}); }

// cs:7937's squares of the distance. True if the player's swinging close by, and it's turned to get away.
bool hover_scared(const Enemy& e) {
    const std::uint16_t across = wrap16(e.s.player_x - e.x());
    const std::uint16_t a = unsigned_gap(across);
    const std::uint16_t b = unsigned_gap(wrap16(e.s.player_y - e.y()));
    const std::uint32_t squares = static_cast<std::uint32_t>(a) * a + static_cast<std::uint32_t>(b) * b;
    e.r().set_w(kDistanceLow, static_cast<std::uint16_t>(squares));
    e.r().set_w(kDistanceHigh, static_cast<std::uint16_t>(squares >> 16));
    if (squares >= kScaredWithin || e.s.attacking == 0) return false;
    if (b >= kCloseRow) {
        e.set_sb(kRunY, 0xc0);
        return true;
    }
    const std::uint8_t run = squares < kVeryScaredWithin ? 0x68 : 0x40;
    e.set_sb(kRunX, as_signed(across) > 0 ? negated(run) : run);
    return true;
}

// cs:79a7: another way to go, roughly at the player and a little above them. cs:39df leaves ah 0, so its mask of ah adds nothing.
void hover_new_course(const Enemy& e) {
    core::Records& r = e.r();
    e.set_sb(kCourseWait, static_cast<std::uint8_t>((e.s.rng.next() & 0xf) + 3));
    auto across = static_cast<std::uint8_t>(scatter_random(r) & 0xf);
    if (as_signed(e.s.player_x) < as_signed(e.x())) across = negated(across);
    r.set_b(kAimX, across);
    auto down = static_cast<std::uint8_t>(scatter_random(r) & 0xf);
    if (as_signed(e.s.player_y) < as_signed(wrap16(e.y() + 0x32))) down = negated(down);
    r.set_b(kAimY, down);
    auto run = static_cast<std::uint8_t>(e.s.rng.next() & 0x1f);
    if (byte_signed(across) < 0) run = negated(run);
    e.set_sb(kRunX, run);
    const int wide = abs_of(wrap16(byte_signed(across)));
    int slope = wide == 0 ? 2 : abs_of(wrap16(byte_signed(down))) * 8 / wide;
    if (slope > 0x20) slope = 0x20;
    e.set_sb(kRunY, byte_signed(down) < 0 ? negated(static_cast<std::uint8_t>(slope)) : static_cast<std::uint8_t>(slope));
}

// cs:7a28: it moves in eighths of a pixel, held in its record.
void hover_move(const Enemy& e) {
    const std::uint16_t fine_x = wrap16(e.sw(kFineX) + byte_signed(e.sb(kRunX)));
    const std::uint16_t fine_y = wrap16(e.sw(kFineY) + byte_signed(e.sb(kRunY)));
    e.set_sw(kFineX, fine_x);
    e.set_sw(kFineY, fine_y);
    e.set_x(wrap16(as_signed(fine_x) >> 3));
    e.set_y(wrap16(as_signed(fine_y) >> 3));
}

}  // namespace

// cs:75c4: crosses the way it first saw the player, and goes once it's been off the screen a while.
void crosser(const Enemy& e) {
    const std::uint8_t mode = e.mode();
    if (mode == 0) {
        const int speed = byte_signed(e.sb(0xd)) * 16;
        e.set_vx(wrap16(as_signed(e.s.player_x) >= as_signed(e.x()) ? speed : -speed));
        e.set_mode(1);
    } else if (mode == 1) {
        if ((e.r().b(wrap16(e.at + entity::kFlags)) & 0x20) != 0) {
            e.set_sb(kRecordAge, 0);
            return;
        }
        const auto age = static_cast<std::uint8_t>(e.sb(kRecordAge) + 1);
        e.set_sb(kRecordAge, age);
        if (age >= kOffScreenFrames) e.set_mode(0xff);
    } else if (mode == 0xff) {
        dying(e);
    }
}

// cs:760f: waits to be seen, then goes up and over at the player.
void popper(const Enemy& e) {
    unload_if_far(e, e.x(), e.y());
    const std::uint8_t mode = e.mode();
    if (mode == 0) {
        if (e.r().b(0xa340) == 0) return;
        e.set_mode(1);
        e.set_sb(kRecordState, e.sb(kRecordState) & 0xef);
        const int speed = byte_signed(e.sb(0xd)) * 16;
        e.set_vx(wrap16(as_signed(e.s.player_x) > as_signed(e.x()) ? speed : -speed));
        e.set_vy(wrap16(-(byte_signed(e.sb(0xe)) * 16)));
    } else if (mode == 1) {
        if (as_signed(e.vy()) < byte_signed(e.sb(0xf)) * 16) e.set_vy(wrap16(e.vy() + 8));
    } else if (mode == 0xff) {
        dying(e);
    }
}

// cs:78ec: waits till the player's near across, then wanders about them, and gets away from a swing.
void hoverer(const Enemy& e) {
    unload_if_far(e, e.x(), e.y());
    const std::uint8_t mode = e.mode();
    if (mode == 0) {
        face_player(e);
        const int across = abs_of(wrap16(e.s.player_x - e.x())) >> 4;
        if (e.sb(0xd) < static_cast<std::uint8_t>(across)) return;
        e.set_mode(1);
        e.set_sb(kCourseWait, 0x18);
        e.set_sb(kRunX, 0);
        e.set_sb(kRunY, 0);
        e.set_sw(kFineX, wrap16(e.x() << 3));
        e.set_sw(kFineY, wrap16(e.y() << 3));
    } else if (mode == 1) {
        face_player(e);
        if (!hover_scared(e)) {
            const auto wait = static_cast<std::uint8_t>(e.sb(kCourseWait) - 1);
            e.set_sb(kCourseWait, wait);
            if ((wait & 0x80) != 0) hover_new_course(e);
        }
        hover_move(e);
    } else if (mode == 0xff) {
        dying(e);
    }
}

}  // namespace systems
