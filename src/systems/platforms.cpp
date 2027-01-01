// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "systems/platforms.hpp"

#include <algorithm>

#include "core/word.hpp"
#include "systems/player_tiles.hpp"

namespace systems {
namespace {

using core::as_signed;
using core::MapView;
using core::Platform;
using core::ProgramData;
using core::sar4;
using core::State;
using core::wrap16;

// The bytes of a platform that overlap in meaning between its two kinds.
constexpr std::size_t kX = 0, kY = 2, kFrame = 4, kFlags = 6, kSpeed = 7, kMode = 0xa, kFall = 0xb, kWait = 0xd, kCount = 0xc, kStep = 0xe;
constexpr std::uint8_t kTouched = 0x40;
constexpr std::uint16_t kFirstPlatform = 0x9107;
constexpr std::uint16_t kFloorKinds = 0x7f5e;

int signed_byte(std::uint8_t v) { return v < 0x80 ? v : v - 0x100; }

// cs:497f, a lift's falling: until it reaches the floor.
void lift_falls(Platform& p, State& s, const ProgramData& data, MapView map) {
    const int speed = p.byte(kSpeed);
    if (speed < 0xc0) p.set_byte(kSpeed, static_cast<std::uint8_t>(p.byte(kSpeed) + 8));
    const int step = speed >> 4;
    s.platform_dy = wrap16(step);
    p.set_word(kFall, wrap16(p.word(kFall) + step));
    const int row = sar4(wrap16(p.word(kY) + p.word(kFall)));
    const int last_row = data.byte(0x2cf5) - 1;
    bool stopped = false;
    if (last_row < row) {
        stopped = row - last_row >= 3;
    } else {
        const auto at = wrap16((row & 0xff) << 8 | (sar4(p.word(kX)) & 0xff));
        const std::uint8_t kind = data.byte(wrap16(kFloorKinds + map.at(at)));
        stopped = kind != 0 && kind != 6;
    }
    if (stopped) {
        p.set_byte(kMode, 2);
        p.set_byte(kWait, 0x16);
    }
}

// cs:492d
void move_lift(Platform& p, State& s, const ProgramData& data, MapView map) {
    s.platform_dx = 0;
    p.set_word(kY, wrap16(p.word(kY) - p.word(kFall)));
    if (p.byte(kMode) == 0) {
        int fall = as_signed(p.word(kFall)) - 8;
        if (fall < 0) {
            fall = 0;
            p.set_byte(kSpeed, 0);
        }
        p.set_word(kFall, wrap16(fall));
        if ((p.byte(kFlags) & kTouched) != 0) {
            bool start = p.byte(kSpeed) != 0;
            if (!start) {
                p.set_byte(kWait, static_cast<std::uint8_t>(p.byte(kWait) - 1));
                start = p.byte(kWait) == 0;
            }
            if (start) {
                p.set_byte(kMode, 1);
                p.set_byte(kSpeed, 0);
            }
        }
    } else if (p.byte(kMode) == 1) {
        lift_falls(p, s, data, map);
    } else if (p.byte(kMode) == 2 && (p.byte(kFlags) & kTouched) == 0) {
        p.set_byte(kWait, static_cast<std::uint8_t>(p.byte(kWait) - 1));
        if (p.byte(kWait) == 0) {
            p.set_byte(kMode, 0);
            p.set_byte(kWait, p.byte(9));
        }
    }
    p.set_word(kY, wrap16(p.word(kY) + p.word(kFall)));
}

// cs:4a20: which way a speed goes, by the platform's direction.
void direction_step(int direction, int speed, int& dx, int& dy) {
    dx = speed;
    dy = speed;
    switch (direction) {
        case 0: dx = 0; dy = -speed; break;
        case 1: dy = -speed; break;
        case 2: dy = 0; break;
        case 3: break;
        case 4: dx = 0; break;
        case 5: dx = -speed; break;
        case 6: dx = -speed; dy = 0; break;
        default: dx = -speed; dy = -speed; break;
    }
}

// cs:49f3
void move_glider(Platform& p, State& s) {
    s.platform_dx = 0;
    s.platform_dy = 0;
    const bool moves = p.byte(kStep) != 0 || signed_byte(p.byte(kSpeed)) < 0 || (p.byte(kFlags) & 0xc0) != 0;
    if (!moves) return;
    int step = signed_byte(p.byte(kStep));
    if (signed_byte(p.byte(kSpeed)) != step) {
        step = signed_byte(static_cast<std::uint8_t>(step + (signed_byte(p.byte(kSpeed)) >= step ? 1 : -1)));
        p.set_byte(kStep, static_cast<std::uint8_t>(step));
    }
    int dx = 0;
    int dy = 0;
    direction_step(p.byte(kFlags) & 7, step, dx, dy);
    dx = signed_byte(static_cast<std::uint8_t>(dx));
    dy = signed_byte(static_cast<std::uint8_t>(dy));
    s.platform_dx = wrap16(dx);
    p.set_word(kX, wrap16(p.word(kX) + dx));
    s.platform_dy = wrap16(dy);
    p.set_word(kY, wrap16(p.word(kY) + dy));
    if (signed_byte(p.byte(kSpeed)) != signed_byte(p.byte(kStep))) return;
    std::uint16_t count = wrap16(p.word(kCount) + 1);
    if (p.word(kMode) == count) {
        p.set_word(kSpeed, wrap16(-p.word(kSpeed)));
        count = 0;
    }
    p.set_word(kCount, count);
}

// cs:4b05: standing on it moves the player with it.
struct ListedPlatform {
    std::uint16_t x;
    std::uint16_t y;
    std::uint16_t frame;
};

bool player_on_platform(State& s, const ProgramData& data, ListedPlatform sprite) {
    if (s.on_platform != 0 || as_signed(sprite.y) <= as_signed(s.player_y)) return false;
    const int dy = as_signed(s.platform_dy);
    const auto player_y = wrap16(s.player_y + std::max(dy, 0));
    if (!sprites_overlap(s, data, {s.player_x, player_y, 7, true}, {sprite.x, sprite.y, sprite.frame, false})) return false;
    s.on_platform = 1;
    s.speed_x_shift = 0;
    s.player_x = wrap16(s.player_x + as_signed(s.platform_dx));
    on_solid_ground(s);
    const std::uint8_t height = data.byte(wrap16(0x7191 + (sprite.frame & 0x1fff) * 2));
    const int top = as_signed(sprite.y) - height;
    if (as_signed(s.player_y) > top) {
        s.player_y = wrap16(top + 1);
        s.speed_y = 1;
    } else {
        s.speed_y = wrap16(as_signed(s.platform_dy) << 4);
    }
    return true;
}

}  // namespace

Step move_platforms(State& s, const ProgramData& data, MapView map) {
    core::Records& r = s.records;
    s.on_platform = 0;
    constexpr std::uint16_t kList = 0x5570;
    constexpr int kListSize = 7;
    int listed = 0;
    for (std::size_t i = 0; i < s.platforms.size(); ++i) {
        Platform& p = s.platforms[i];
        if (p.word(kFrame) == 0xffff) continue;
        if ((p.byte(kFlags) & 0xf) == 8) {
            move_lift(p, s, data, map);
        } else {
            move_glider(p, s);
        }
        const int on_x = as_signed(wrap16(p.word(kX) - (s.camera_col << 4)));
        if (on_x >= 0x160 || on_x <= -0x20) continue;
        const int on_y = as_signed(wrap16(p.word(kY) - (s.camera_row << 4)));
        if (listed == kListSize) return not_written(s, 0x4aec);
        const auto out = static_cast<std::uint16_t>(kList + listed * 0x12);
        r.set_w(out, p.word(kX));
        if (on_y >= 0xd0 || on_y <= -0x20) continue;
        r.set_w(wrap16(out + 2), p.word(kY));
        r.set_w(wrap16(out + 4), p.word(kFrame));
        r.set_w(wrap16(out + 9), wrap16(kFirstPlatform + static_cast<int>(i) * 0xf));
        bool carried = false;
        if (as_signed(s.speed_y) > -0x10) {
            p.set_byte(kFlags, p.byte(kFlags) | kTouched);
            carried = player_on_platform(s, data, {p.word(kX), p.word(kY), p.word(kFrame)});
        }
        if (!carried) {
            p.set_byte(kFlags, p.byte(kFlags) & static_cast<std::uint8_t>(~kTouched));
            r.set_w(wrap16(out + 2), wrap16(r.w(wrap16(out + 2)) - 2));
        }
        ++listed;
    }
    if (listed == kListSize) return not_written(s, 0x4af9);
    for (; listed < kListSize; ++listed) r.set_w(static_cast<std::uint16_t>(kList + listed * 0x12 + 4), 0xffff);
    return Step::Done;
}

}  // namespace systems
