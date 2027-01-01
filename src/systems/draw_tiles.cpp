// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "systems/draw_tiles.hpp"

#include "core/video.hpp"

#include "core/word.hpp"
#include "systems/tile_layout.hpp"

namespace systems {
namespace {

using core::Planar;
using core::ProgramData;
using core::State;
using core::wrap16;
using namespace layout;

constexpr std::uint16_t kPageVisibleBytes = 0x1900;   // cs:383f
constexpr std::uint16_t kBackCopyEnd = 0x5d40;        // cs:3d84
constexpr std::uint16_t kBackCopyBytes = 0x1e00;
constexpr std::uint16_t kFrontTileNumbers = 0x8167;   // cs:37fd

std::uint16_t row_offset(std::uint16_t at, int row) { return wrap16(at + row * kRowBytes); }

void and_row(Planar& vram, std::uint16_t at, std::uint16_t mask) {
    vram.and_all_planes(at, static_cast<std::uint8_t>(mask));
    vram.and_all_planes(wrap16(at + 1), static_cast<std::uint8_t>(mask >> 8));
}

// cs:3d84: 16 rows from the copy behind the scenery. Its target wraps within the copy.
void redraw_from_back(const State& s, Planar& vram, std::uint16_t at) {
    std::uint16_t from = wrap16(s.redraw_from - kRowBytes * s.fine_y);
    for (int row = 0; row < kTileRows; ++row) {
        vram.copy_all_planes(at, from);
        vram.copy_all_planes(wrap16(at + 1), wrap16(from + 1));
        at = wrap16(at + kRowBytes);
        from = wrap16(from + kRowBytes);
        if (row + 1 < kTileRows && at >= kBackCopyEnd) at = wrap16(at - kBackCopyBytes);
    }
}

void copy_tile(Planar& vram, std::uint16_t from, std::uint16_t at) {
    for (int row = 0; row < kTileRows; ++row) {
        const std::uint16_t source = wrap16(from + row * 2);
        vram.copy_all_planes(row_offset(at, row), source);
        vram.copy_all_planes(wrap16(row_offset(at, row) + 1), wrap16(source + 1));
    }
}

// cs:3c3e and on: cut the kind's shape out, then OR the tile's copy in plane by plane.
void mask_in_tile(const ProgramData& data, Planar& vram, std::uint8_t kind, std::uint16_t from, std::uint16_t at) {
    const std::uint16_t masks = wrap16(kTileMasks + (kind - kFirstMaskedKind) * kTilePlaneBytes);
    for (int row = 0; row < kTileRows; ++row) and_row(vram, row_offset(at, row), data.word(wrap16(masks + row * 2)));
    for (int plane = 0; plane < Planar::kPlanes; ++plane) {
        for (int row = 0; row < kTileRows; ++row) {
            const std::uint16_t source = wrap16(from + row * 2);
            const auto value = static_cast<std::uint16_t>(vram.at(plane, source) | vram.at(plane, wrap16(source + 1)) << 8);
            vram.or_word(plane, row_offset(at, row), value);
        }
    }
}

std::uint16_t front_tile_word(const ProgramData& tile_pixels, std::uint16_t tile, int plane, int row) {
    return tile_pixels.word(wrap16(tile + row * 2 + plane * kTilePlaneBytes));
}

// Its colour-0 pixels are the ones with no bit in any plane.
void cut_out_opaque(const ProgramData& tile_pixels, std::uint16_t tile, Planar& vram, std::uint16_t at) {
    for (int row = 0; row < kTileRows; ++row) {
        std::uint16_t opaque = 0;
        for (int plane = 0; plane < Planar::kPlanes; ++plane) opaque |= front_tile_word(tile_pixels, tile, plane, row);
        and_row(vram, row_offset(at, row), static_cast<std::uint16_t>(~opaque));
    }
}

void or_tile_planes(const ProgramData& tile_pixels, std::uint16_t tile, Planar& vram, std::uint16_t at) {
    for (int plane = 0; plane < Planar::kPlanes; ++plane) {
        for (int row = 0; row < kTileRows; ++row) vram.or_word(plane, row_offset(at, row), front_tile_word(tile_pixels, tile, plane, row));
    }
}

}  // namespace

std::uint16_t front_tile_of(const ProgramData& data, std::uint16_t map_byte) { return data.word(wrap16(kFrontTileNumbers + map_byte * 2)); }

bool draw_front_tile(const State& s, const ProgramData& data, const ProgramData& tile_pixels, Planar& vram, std::uint16_t map_position,
                     std::uint16_t map_byte) {
    const auto col = static_cast<std::uint8_t>(map_position - s.camera_col);
    const auto row = static_cast<std::uint8_t>((map_position >> 8) - s.camera_row);
    const std::uint16_t page = s.back_page;
    const std::uint16_t at = wrap16(page + row * 4 * 0xa0 + col * 2 - kRowBytes * s.fine_y);
    if (at < page || at >= wrap16(page + kPageVisibleBytes)) return false;

    const auto tile = static_cast<std::uint16_t>(front_tile_of(data, map_byte) << 7);
    if (s.video != nullptr && &vram == &s.video->vram) {
        core::SceneOp op;
        op.kind = core::SceneOp::Kind::Front;
        op.map_position = map_position;
        op.map_byte = map_byte;
        op.camera_col = s.camera_col;
        op.camera_row = s.camera_row;
        op.fine_y = s.fine_y;
        s.video->scene.add(op);
    }
    cut_out_opaque(tile_pixels, tile, vram, at);
    or_tile_planes(tile_pixels, tile, vram, at);
    return true;
}

std::uint16_t draw_map_tile(const State& s, const ProgramData& data, Planar& vram, std::uint8_t tile, std::uint16_t at) {
    if (s.video != nullptr && &vram == &s.video->vram) s.video->scene.tile_drawn(at, {true, false, tile, 0, s.redraw_from, s.fine_y});
    const std::uint8_t kind = data.byte(wrap16(kTileKinds + tile));
    const std::uint16_t from = wrap16(kTileCopies + tile * kTilePlaneBytes);
    if (kind == kKindPlain) {
        copy_tile(vram, from, at);
    } else {
        redraw_from_back(s, vram, at);
        if (kind != kKindBehindOnly) mask_in_tile(data, vram, kind, from, at);
    }
    return wrap16(at + 2);
}

std::uint16_t flip_pages(State& s) {
    const std::uint16_t shown = s.back_page;
    s.back_page = s.front_page;
    s.front_page = shown;
    if (s.video != nullptr) s.video->scene.wipe = {};  // a page of its own on show
    return shown;
}

bool draw_changed_tile(const core::State& s, const core::ProgramData& data, std::uint8_t tile, std::uint16_t cell) {
    const auto col = static_cast<std::uint8_t>(cell & 0xff);
    const auto row = static_cast<std::uint8_t>(cell >> 8);
    if (static_cast<std::uint8_t>(col - s.camera_col) >= 0x14 || static_cast<std::uint8_t>(row - s.camera_row) >= 0xc) return false;
    if (s.video != nullptr) {
        const auto place = static_cast<std::uint16_t>(layout::kDrawTarget + (row % 0xc) * 0x280 + (col % 0x14) * 2);
        draw_map_tile(s, data, s.video->vram, tile, place);
    }
    return true;
}

}  // namespace systems
