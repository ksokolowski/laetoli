// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "systems/player_tiles.hpp"

#include <utility>

#include "core/word.hpp"
#include "systems/draw_tiles.hpp"
#include "systems/life_lost.hpp"
#include "systems/level_rules.hpp"
#include "systems/player_motion.hpp"
#include "systems/tile_layout.hpp"
#include "systems/sparkles.hpp"

namespace systems {
namespace {

using core::as_signed;
using core::MapView;
using core::ProgramData;
using core::sar4;
using core::State;
using core::wrap16;

constexpr std::uint16_t kWallKinds = 0x7e5e;    // cs:5c18
constexpr std::uint16_t kFloorKinds = 0x7f5e;   // cs:5ba8
constexpr std::uint16_t kTileFlags = 0x805e;    // cs:5bcd
constexpr std::uint16_t kFloorHeights = 0x8e1d; // cs:6437
constexpr std::uint16_t kSpriteHeights = 0x7191; // cs:5aa8
constexpr std::uint8_t kFlagSparkle = 0x10;
constexpr std::uint8_t kFlagBumps = 0x20;

struct Tiles {
    Tiles(State& state, const ProgramData& tables, MapView level_map) : s(state), data(tables), map(level_map) {}

    State& s;
    const ProgramData& data;
    MapView map;

    std::uint8_t flags(std::uint8_t tile) const { return data.byte(wrap16(kTileFlags + tile)); }
    std::uint8_t wall_kind(std::uint16_t at) const { return data.byte(wrap16(kWallKinds + map.at(at))); }
};

std::uint16_t page_of(int row_and_col) { return wrap16(row_and_col); }

// cs:6401
void not_standing(State& s) { s.landed |= 1; }

// cs:661a: a slope's height at the player's column, if the tile's a slope.
int slope_height(const State& s, std::uint8_t value) {
    if ((value & 0x30) == 0) return static_cast<std::int8_t>(value);
    const auto across = static_cast<std::uint8_t>((s.player_x & 0xf) / 3);
    const auto base = static_cast<std::uint8_t>(value & 0xf);
    const auto height = static_cast<std::uint8_t>((value & 0x10) != 0 ? base + across : base - across);
    return static_cast<std::int8_t>(height);
}

// cs:647c on: a landing after a long enough fall bounces, and marks the ground.
void land_after_fall(State& s) {
    if (s.falling_frames > 4) {
        drop_trail_marker(s);
        const bool far_enough = as_signed(wrap16(s.player_y - s.fall_start_y)) >= 0x20 && as_signed(s.speed_y) >= 0x50;
        if (far_enough) {
            s.fall_start_y = s.player_y;
            if (s.falling_frames >= 0x14 && as_signed(s.speed_y) > 0xa0) s.shake_left = 8;
            if (s.falling_frames > 0xa) {
                if ((s.camera_lock_flags & 1) == 0) s.speed_y = 0xffe0;
                s.sprite_frame = static_cast<std::uint16_t>((s.sprite_frame & 0xe000) | 0xc);
                s.falling_frames = 0;
                return;
            }
        }
    }
    s.speed_y = 0;
    on_solid_ground(s);
}

// cs:641f
void stand_on(Tiles& t, std::uint16_t at) {
    State& s = t.s;
    s.speed_x_shift = 0;
    if (as_signed(s.speed_y) < 0) {
        not_standing(s);
        return;
    }
    s.gliding = 0;
    s.player_y = static_cast<std::uint16_t>(s.player_y & 0xfff0);
    const auto here = t.data.byte(wrap16(kFloorHeights + t.map.at(at)));
    if (here != 0) {
        int rise = slope_height(s, here);
        const int fall_step = sar4(s.speed_y);
        if (fall_step > 0 && rise >= fall_step) rise = fall_step;
        s.player_y = wrap16(s.player_y + rise);
    } else {
        const auto above = t.data.byte(wrap16(kFloorHeights + t.map.at(wrap16(at - 0x100))));
        if (above != 0) {
            const int rise = slope_height(s, above);
            if (rise < 0x10) s.player_y = wrap16(s.player_y + rise - 0x10);
        }
    }
    land_after_fall(s);
}

// cs:65ef
void over_a_gap(Tiles& t, std::uint16_t at) {
    State& s = t.s;
    if (s.speed_y == 0) {
        const auto below = t.data.byte(wrap16(kFloorHeights + t.map.at(wrap16(at + 0x100))));
        if (below != 0 && slope_height(s, below) < 0x10) {
            s.player_y = wrap16(s.player_y + 0x10);
            stand_on(t, wrap16(at + 0x100));
            return;
        }
    }
    not_standing(s);
}

// The table at ds:7d9b.
Step on_floor_kind(Tiles& t, std::uint8_t kind, std::uint16_t at) {
    switch (kind) {
        case 0: over_a_gap(t, at); return Step::Done;
        case 1: stand_on(t, at); return Step::Done;
        case 2:
            stand_on(t, at);
            t.s.speed_x_shift = 1;
            return Step::Done;
        case 3: case 4:  // cs:6660 and cs:6669
            stand_on(t, at);
            t.s.speed_x_shift = static_cast<std::uint8_t>(kind == 3 ? 2 : 3);
            return Step::Done;
        case 5:  // cs:6645
            t.s.speed_x_shift = 0;
            if (t.s.warp_ready != 0) {
                not_standing(t.s);
            } else {
                stand_on(t, at);
            }
            return Step::Done;
        case 6: lose_life(t.s); return Step::Done;  // cs:65af
        default: return not_written(t.s, 0x7d9b);
    }
}

// cs:5c7b
Step tile_changed(Tiles& t, std::uint8_t tile, std::uint16_t at) {
    if (t.data.byte(wrap16(layout::kTileKinds + tile)) < 1) {  // cs:653d
        if (draw_changed_tile(t.s, t.data, tile, at)) t.s.tiles_animate = 1;
        return Step::Done;
    }
    t.s.redraw_all = 1;
    t.s.redraw_marker = 0x55aa;
    return Step::Done;
}

// cs:5bcd: the tile last pressed returns, step by step, to where it started.
Step release_bumped_tile(Tiles& t) {
    State& s = t.s;
    const std::uint16_t at = s.bumped_tile;
    int tile = t.map.at(at);
    for (;;) {
        --tile;
        const auto now = static_cast<std::uint8_t>(tile);
        if ((t.flags(now) & kFlagBumps) == 0) {
            s.bumped_tile = 0x55aa;
            return Step::Done;
        }
        t.map.set(at, now);
        if (tile_changed(t, now, at) == Step::NotWritten) return Step::NotWritten;
    }
}

// cs:5be8: stepping on a tile that gives.
Step press_tile(Tiles& t, std::uint16_t at) {
    const std::uint8_t tile = t.map.at(at);
    if ((t.flags(tile) & kFlagBumps) == 0) return Step::Done;
    t.s.bumped_tile = at;
    const auto pressed = static_cast<std::uint8_t>(tile + 1);
    t.map.set(at, pressed);
    return tile_changed(t, pressed, at);
}

Step update_bumped_tile(Tiles& t, std::uint16_t under) {
    if (t.s.bumped_tile == under) return Step::Done;
    if (t.s.bumped_tile != 0x55aa && release_bumped_tile(t) == Step::NotWritten) return Step::NotWritten;
    return press_tile(t, under);
}

// cs:5c3e: on a tile that pushes, step off the side that's free.
void step_off_sideways(Tiles& t, std::uint16_t at) {
    State& s = t.s;
    int side = as_signed(s.speed_x) > 0 ? -1 : 1;
    std::uint16_t look = wrap16(at + side);
    if (t.wall_kind(wrap16(look + 0x100)) != 0) {
        side = -side;
        look = wrap16(look + 2 * side);
        if (t.wall_kind(wrap16(look + 0x100)) != 0) return;
    }
    s.player_x = wrap16(s.player_x + 2 * side);
}

// cs:5c0b: what's at head height, moving up or level.
Step check_head(Tiles& t, std::uint16_t at) {
    State& s = t.s;
    const std::uint8_t beside = t.wall_kind(wrap16(at + 0x100));
    const std::uint8_t kind = t.flags(t.map.at(at)) & 0xf;
    if (kind == 2) lose_life(s);  // cs:65af
    if (kind == 1) {
        // With no speed, cs:668b looks through ds:6bb1, which nothing ever sets. It reads past the map, finds no wall, and does nothing.
        if (s.speed_y != 0) {
            s.speed_y = 0;
            s.player_y = wrap16((s.player_y & 0xfff0) + 0x10);
        }
    } else if (kind != 0 && kind != 2) {
        return not_written(s, 0x7da9);
    }
    if ((beside & 1) != 0 && as_signed(s.player_y) > 0) step_off_sideways(t, at);
    return Step::Done;
}

// cs:5b81
Step collide_vertically(Tiles& t, std::uint16_t at) {
    State& s = t.s;
    if (as_signed(s.player_y) <= -1) {
        fall(s);
        s.landed = 0xff;
        return Step::Done;
    }
    const auto under = wrap16(at + 0x100);
    const std::uint8_t tile = (under >> 8) < t.data.byte(0x2cf5) ? t.map.at(under) : std::uint8_t{0};
    const std::uint8_t kind = t.data.byte(wrap16(kFloorKinds + tile));
    if (update_bumped_tile(t, under) == Step::NotWritten) return Step::NotWritten;
    if (on_floor_kind(t, kind, under) == Step::NotWritten) return Step::NotWritten;
    if (at < 0x100 || as_signed(s.speed_y) > 0) return Step::Done;
    return check_head(t, wrap16(at - 0x100));
}

// The table at ds:7d95, for what's beside the player.
Step against_wall_kind(Tiles& t, std::uint8_t kind, std::uint16_t at) {
    State& s = t.s;
    switch (kind) {
        case 0:
            if ((t.flags(t.map.at(at)) & kFlagSparkle) != 0) start_sparkle(s);
            return Step::Done;
        case 1:  // cs:6407
            s.player_x = wrap16(s.player_x - sar4(s.speed_x));
            s.speed_x = 0;
            return Step::Done;
        case 2:
            lose_life(s);  // cs:65af
            return Step::Done;
        default: return on_floor_kind(t, static_cast<std::uint8_t>(kind - 3), at);
    }
}

// cs:5c92 and cs:5cac: up the player's height, on the side it's moving.
Step collide_sideways(Tiles& t, std::uint16_t at, std::uint8_t height) {
    if (against_wall_kind(t, t.wall_kind(at), at) == Step::NotWritten) return Step::NotWritten;
    int left = height;
    while (at >= 0x100) {
        at = wrap16(at - 0x100);
        left -= 0x10;
        if (left <= 0) break;
        const std::uint8_t kind = t.wall_kind(at);
        if ((kind == 4 || kind == 2) && against_wall_kind(t, kind, at) == Step::NotWritten) return Step::NotWritten;
    }
    return Step::Done;
}

// cs:5a96, its tests from cs:5ac3 to cs:5b18: past the view's sides, above its top while ds:8166's bit 4 holds the camera, or below the map.
bool outside_the_view(const State& s, const ProgramData& data) {
    const int row = sar4(s.player_y) - as_signed(s.camera_row);
    const int col = sar4(s.player_x) - as_signed(s.camera_col);
    if ((row < 0 ? -row : row) > 0xb || (col < 0 ? -col : col) > 0x14) return true;
    if ((s.camera_lock_flags & 4) != 0 && as_signed(s.player_y) < as_signed(wrap16(s.camera_row << 4))) return true;
    return as_signed(s.player_y) >= 0 && as_signed(s.player_y) > ((data.byte(0x2cf5) + 1) << 4);
}

std::uint8_t frame_table(const ProgramData& data, std::uint16_t table, std::uint16_t frame) { return data.byte(wrap16(table + (frame & 0x1fff) * 2)); }

// An empty slot's frame reads past the table, to ds:b528: what start-up left past the program's data, the same in all 16 levels' captures. The engine doesn't hold that memory.
int hot_x_of(const ProgramData& data, std::uint16_t frame) {
    constexpr std::uint16_t kEmptyFrame = 0x1fff;
    constexpr int kPastTheTable = 0xbb;
    return (frame & kEmptyFrame) == kEmptyFrame ? kPastTheTable : frame_table(data, 0x752a, frame);
}

}  // namespace

// cs:64df, which cs:64d9 falls through into: on the ground, the jump's ready again.
void on_solid_ground(State& s) {
    s.jump_wait = core::saturating_dec(s.jump_wait);
    s.rise_step = 0;
    s.landed = 2;
    s.fall_start_y = s.player_y;
}

bool sprites_overlap(State& s, const ProgramData& data, SpriteBox a, SpriteBox b) {
    s.overlap_seen = 0;
    const int apart_x = as_signed(wrap16(a.x - b.x));
    if ((apart_x < 0 ? -apart_x : apart_x) >= 0x40) return false;
    const int apart_y = as_signed(wrap16(a.y - b.y));
    if ((apart_y < 0 ? -apart_y : apart_y) >= 0x46) return false;
    if (as_signed(a.y) < as_signed(b.y)) std::swap(a, b);  // a is the lower
    const int height = frame_table(data, kSpriteHeights, a.frame);
    const int top = as_signed(a.y) - height;
    if (top >= as_signed(b.y)) return false;
    if (s.overlap_for_weapon == 0) {
        const int depth = as_signed(b.y) - top;
        const bool deep = as_signed(s.speed_y) < 0x80 && (depth > height / 2 || a.is_player);
        if (!deep) {
            ++s.overlap_seen;
            s.overlap_depth = wrap16(depth);
        }
    }
    const int left_a = as_signed(a.x) - hot_x_of(data, a.frame);
    const int left_b = as_signed(b.x) - hot_x_of(data, b.frame);
    const bool a_is_left = left_b >= left_a;
    int width = a_is_left ? frame_table(data, 0x7190, a.frame) : frame_table(data, 0x7190, b.frame);
    const int left = a_is_left ? left_a : left_b;
    const int right = a_is_left ? left_b : left_a;
    if (s.overlap_for_weapon == 0) width >>= 1;
    return left + width > right;
}

Step collide_with_map(State& s, const ProgramData& data, MapView map) {
    Tiles t(s, data, map);
    const int feet_row = sar4(s.player_y) - 1;
    const std::uint16_t row_offset = page_of(feet_row << 8);
    const std::uint8_t height = data.byte(wrap16(kSpriteHeights + (s.sprite_frame & 0x1fff) * 2));
    const int ahead = as_signed(s.speed_x) > 0 ? 9 : (as_signed(s.speed_x) < 0 ? -9 : 0);
    const std::uint16_t at = wrap16(sar4(s.player_x) + row_offset);

    if (outside_the_view(s, data)) {  // cs:5b18
        if (rules_of(data).falling_ends_game) {
            s.demo_over = 0xff;
        } else {
            fall_out_of_level(s);
        }
    }

    s.landed = 0;
    if (collide_vertically(t, at) == Step::NotWritten) return Step::NotWritten;
    if (s.landed == 1) {
        if (s.on_platform != 0) {
            on_solid_ground(s);
            s.falling_frames = 0;
        } else {
            fall(s);
            if (as_signed(s.speed_y) > 0) {
                s.falling_frames = static_cast<std::uint8_t>(s.falling_frames + 1);
            }
        }
    } else {
        s.falling_frames = 0;
    }
    if (as_signed(s.player_y) <= 0) return Step::Done;
    const std::uint16_t beside = wrap16(sar4(wrap16(s.player_x + ahead)) + row_offset);
    return collide_sideways(t, beside, height);
}

}  // namespace systems
