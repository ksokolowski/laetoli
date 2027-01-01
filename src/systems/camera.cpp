// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "systems/camera.hpp"

#include "core/video.hpp"
#include "core/word.hpp"
#include "systems/draw_tiles.hpp"

namespace systems {
namespace {

using core::as_signed;
using core::MapView;
using core::ProgramData;
using core::sar4;
using core::State;
using core::wrap16;

constexpr int kViewCols = 0x14;
constexpr int kViewRows = 0xb;
constexpr std::uint16_t kCatchUpSteps = 0x78c6;   // cs:5759
constexpr std::uint16_t kCatchUpStepsAlt = 0x78c4;  // cs:575d

constexpr std::uint16_t kBackCopyEnd = 0x5d40, kBackCopyBytes = 0x1e00;

// What cs:348d and cs:350c do with each tile: note it, and draw it in the back copy. Returns the next place along.
std::uint16_t draw_scrolled_tile(State& s, const ProgramData& data, std::uint8_t tile, std::uint16_t at) {
    s.tiles_animate |= data.byte(wrap16(0x6988 + tile));
    s.view_tile_flags |= data.byte(wrap16(0x805e + tile));
    s.redraw_all |= data.byte(wrap16(0x4df8 + tile));
    if (at >= kBackCopyEnd) at = wrap16(at - kBackCopyBytes);
    return s.video != nullptr ? draw_map_tile(s, data, s.video->vram, tile, at) : wrap16(at + 2);
}

// cs:350c
void draw_column(State& s, const ProgramData& data, MapView map, std::uint16_t column_on_screen) {
    s.redraw_from = wrap16(column_on_screen + 0x7e80);
    std::uint16_t place = wrap16(column_on_screen * 2 + s.scroll_base);
    if (wrap16(column_on_screen + s.camera_wrap_col) >= 0x14) place = wrap16(place - 0x28);
    std::uint16_t at = wrap16((s.camera_row << 8) + ((s.camera_col + column_on_screen) & 0xff));
    for (int row = 0; row < 12; ++row) {
        place = wrap16(draw_scrolled_tile(s, data, map.at(at), place) + 0x27e);
        s.redraw_from = wrap16(s.redraw_from + 0x40);
        at = wrap16(at + 0x100);
    }
}

// cs:348d
void draw_row(State& s, const ProgramData& data, MapView map, std::uint16_t row_on_screen, std::uint16_t place) {
    s.redraw_from = wrap16(place + 0x7e80);
    std::uint16_t into = wrap16(place + s.scroll_base);
    std::uint16_t wrap_col = s.camera_wrap_col;
    std::uint16_t at = wrap16(((s.camera_row + row_on_screen) << 8) + (s.camera_col & 0xff));
    for (int col = 0; col < 20; ++col) {
        into = draw_scrolled_tile(s, data, map.at(at), into);
        s.redraw_from = wrap16(s.redraw_from + 2);
        at = wrap16(at + 1);
        wrap_col = wrap16(wrap_col + 1);
        if (wrap_col >= 0x14) {
            into = wrap16(into - 0x28);
            wrap_col = 0;
        }
    }
}

// cs:3588
void update_scroll_base(State& s) {
    const int row = s.camera_wrap_row * 256;
    s.scroll_base = wrap16(s.camera_wrap_col * 2 + row / 2 + row * 2 + 0x3f40);
}

struct CatchUp {
    std::uint16_t row;
    bool now;
};

// cs:5697: which row the player should be on, and whether that calls for moving. Each case has one row for far away and one for near.
CatchUp wanted_row(const State& s, int distance) {
    if (s.speed_y != 0) return distance >= 9 ? CatchUp{3, true} : CatchUp{8, distance <= 2};
    if ((s.camera_lock_flags & 1) != 0) return distance >= 8 ? CatchUp{7, true} : CatchUp{6, distance <= 5};
    return distance >= 0xa ? CatchUp{9, true} : CatchUp{8, distance <= 3};
}

// How far the camera moves in a frame, from how far it has to go.
// A camera a pixel past its row reads the byte before the table, the top of the pointer cs:575d adds, so from memory as it now is.
std::uint8_t catch_up_step(const State& s, int distance, bool settling) {
    if (settling) return 0x10;
    const auto at = wrap16(distance);
    if (s.redraw_all != 0) return s.records.b(wrap16(s.records.w(kCatchUpStepsAlt) + at));
    return s.records.b(wrap16(kCatchUpSteps + at));
}

// cs:57a8
void follow_x(State& s, const ProgramData& data, MapView map) {
    const int on_screen = sar4(s.player_x) - as_signed(s.camera_col);
    const bool moved_or_off = wrap16(on_screen) >= kViewCols || s.on_platform != 0 || s.speed_x != 0;
    if (!moved_or_off) {
        s.camera_catching_x = 0;
    } else if (s.camera_catching_x != 0) {
        const bool still_going = s.camera_catching_x == 1 ? (on_screen > 5 && scroll_right(s, data, map)) : (on_screen < 0xf && scroll_left(s, data, map));
        if (!still_going) s.camera_catching_x = 0;
    } else if (s.speed_x != 0 ? (s.speed_x & 0x8000) == 0 : on_screen >= 0xa) {
        if (on_screen >= 0x10) s.camera_catching_x = 1;
    } else if (on_screen <= 4) {
        s.camera_catching_x = 2;
    }
}

// cs:56ea: towards the row wanted, unless the level's lowest view is in the way.
void catch_up_y(State& s, const ProgramData& data, MapView map, int distance, bool settling) {
    const int floor_row = as_signed(data.word(0x815e));
    const bool low_enough = s.player_y > wrap16((floor_row + 0xb) << 4);
    const int target = as_signed(s.camera_target_row);
    const int pixel_y = as_signed(s.player_y) - s.fine_y;
    const int target_y = (as_signed(s.camera_row) + target) << 4;
    const bool up = (!low_enough && floor_row < as_signed(s.camera_row) - 1) || target > distance;
    if (!up && (target == distance || (!low_enough && as_signed(s.camera_row) > floor_row))) {
        s.camera_catching_y = 0;
        return;
    }
    const bool moved = up ? scroll_up(s, data, map, catch_up_step(s, target_y - pixel_y, settling))
                          : scroll_down(s, data, map, catch_up_step(s, pixel_y - target_y, settling));
    if (!moved) s.camera_catching_y = 0;
}

}  // namespace

bool scroll_left(State& s, const ProgramData& data, MapView map) {
    if (s.camera_col == 0) return false;
    --s.camera_col;
    s.camera_wrap_col = s.camera_wrap_col == 0 ? 0x13 : wrap16(s.camera_wrap_col - 1);
    update_scroll_base(s);
    draw_column(s, data, map, 0);
    return true;
}

bool scroll_up(State& s, const ProgramData& data, MapView map, std::uint8_t step) {
    if (s.camera_row == 0) return false;
    s.scrolled = static_cast<std::uint8_t>(s.scrolled + 1);
    s.fine_y = static_cast<std::uint8_t>(s.fine_y - step);
    if ((s.fine_y & 0x80) == 0) return true;
    s.fine_y = static_cast<std::uint8_t>(s.fine_y + 0x10);
    --s.camera_row;
    s.camera_wrap_row = s.camera_wrap_row == 0 ? 0xb : wrap16(s.camera_wrap_row - 1);
    update_scroll_base(s);
    draw_row(s, data, map, 0, 0);
    return true;
}

bool scroll_down(State& s, const ProgramData& data, MapView map, std::uint8_t step) {
    const int last = data.byte(0x2cf5) - kViewRows;
    if (s.camera_row >= last) return false;
    s.scrolled = static_cast<std::uint8_t>(s.scrolled + 1);
    s.fine_y = static_cast<std::uint8_t>(s.fine_y + step);
    if (s.fine_y < 0x10) return true;
    s.fine_y = static_cast<std::uint8_t>(s.fine_y - 0x10);
    ++s.camera_row;
    if (s.camera_row >= last) s.fine_y = 0;
    s.camera_wrap_row = s.camera_wrap_row + 1 >= 0xc ? 0 : wrap16(s.camera_wrap_row + 1);
    update_scroll_base(s);
    draw_row(s, data, map, 0xb, 0x1b80);
    return true;
}

namespace {

int camera_limit(const State& s) {
    const int past_end = sar4(s.player_x) - kViewCols;
    const std::uint16_t right_edge = s.records.w(0x8164);
    return as_signed(right_edge) >= past_end ? right_edge : 0xec;
}

}  // namespace

int columns_in_reach(const State& s) { return camera_limit(s) + kViewCols; }

int rows_in_reach(const ProgramData& data) { return data.byte(0x2cf5); }

bool scroll_right(State& s, const ProgramData& data, MapView map) {
    if (s.camera_col >= camera_limit(s)) return false;
    ++s.camera_col;
    s.camera_wrap_col = s.camera_wrap_col + 1 >= 0x14 ? 0 : wrap16(s.camera_wrap_col + 1);
    update_scroll_base(s);
    draw_column(s, data, map, 0x13);
    return true;
}

void follow_player(State& s, const ProgramData& data, MapView map, bool settling) {
    if (s.camera_held != 0) return;
    if ((s.camera_lock_flags & 2) == 0) follow_x(s, data, map);
    if (!settling && (s.camera_lock_flags & 4) != 0) {
        scroll_down(s, data, map, 1);
        return;
    }
    if (s.speed_y == 0) s.camera_catching_y = 0;
    const int distance = sar4(s.player_y) - as_signed(s.camera_row);
    const CatchUp wanted = wanted_row(s, distance);
    if (wanted.now) {
        s.camera_target_row = wanted.row;
        s.camera_catching_y = static_cast<std::uint8_t>(s.camera_catching_y + 1);
    }
    if (s.camera_catching_y != 0) catch_up_y(s, data, map, distance, settling);
}

}  // namespace systems
