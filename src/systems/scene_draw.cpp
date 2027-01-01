// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "systems/scene_draw.hpp"

#include <memory>

#include "core/word.hpp"
#include "systems/draw_frame.hpp"
#include "systems/draw_tiles.hpp"

namespace systems {
namespace {

constexpr std::uint16_t kTileCopies = 0x5e80, kTileBytes = 0x20, kRowBytes = 0x28;
constexpr int kTileLines = 16, kPageBytes = 8000;

// cs:6c0d's way: the tile's copy as it is.
void copy_tile(core::Planar& vram, std::uint8_t tile, std::uint16_t at) {
    auto from = static_cast<std::uint16_t>(kTileCopies + tile * kTileBytes);
    for (int line = 0; line < kTileLines; ++line) {
        vram.copy_all_planes(at, from);
        vram.copy_all_planes(core::wrap16(at + 1), core::wrap16(from + 1));
        at = core::wrap16(at + kRowBytes);
        from = core::wrap16(from + 2);
    }
}

void draw_cells(const core::SceneCells& cells, const core::ProgramData& data, core::Planar& vram) {
    core::State t;  // once a page: a State is 64 KB, and a tile reads only the two set below
    for (int row = 0; row < core::Scene::kCellRows; ++row) {
        for (int col = 0; col < core::Scene::kCellCols; ++col) {
            const core::SceneCell& cell = cells[static_cast<std::size_t>(row) * core::Scene::kCellCols + static_cast<std::size_t>(col)];
            if (!cell.drawn) continue;
            const auto at = static_cast<std::uint16_t>(core::Scene::kBackCopy + row * core::Scene::kCellRowBytes + col * 2);
            if (cell.copied) {
                copy_tile(vram, cell.tile, at);
                continue;
            }
            t.redraw_from = cell.redraw_from;
            t.fine_y = cell.fine_y;
            draw_map_tile(t, data, vram, cell.tile, at);
        }
    }
}

void draw_ops(const core::PageScene& page, const core::ProgramData& data, core::Video& video) {
    const core::ProgramData front_tiles(video.front_tiles.data());
    for (const core::SceneOp& op : page.ops) {
        if (op.kind == core::SceneOp::Kind::Sprite) {
            if (op.margin) continue;
            draw_sprite(video, data, page.page, {op.frame, op.flipped, op.left, op.bottom, static_cast<SpriteLook>(op.look), op.slot});
        } else if (op.kind == core::SceneOp::Kind::Front) {
            if (op.margin) continue;
            core::State f;
            f.camera_col = op.camera_col;
            f.camera_row = op.camera_row;
            f.fine_y = op.fine_y;
            f.back_page = page.page;
            draw_front_tile(f, data, front_tiles, video.vram, op.map_position, op.map_byte);
        } else {
            for (int plane = 0; plane < core::Planar::kPlanes; ++plane) {
                if ((op.planes >> plane & 1) != 0) video.vram.at(plane, op.at) |= op.bits;
            }
        }
    }
}

}  // namespace

void draw_scene_cells(const core::SceneCells& cells, const core::ProgramData& data, core::Planar& vram) { draw_cells(cells, data, vram); }

bool draw_scene(core::Video& copy, const core::ProgramData& data, std::uint16_t page_at) {
    const core::PageScene* found = copy.scene.of_page(page_at);
    if (found == nullptr) return false;
    const core::PageScene page = *found;
    const core::StatusShown status = copy.scene.status;
    core::Planar& vram = copy.vram;
    for (int i = 0; i < core::Scene::kCellRows * core::Scene::kCellRowBytes; ++i) vram.and_all_planes(core::wrap16(core::Scene::kBackCopy + i), 0);
    for (int i = 0; i < kPageBytes; ++i) vram.and_all_planes(core::wrap16(page.page + i), 0);
    draw_cells(page.cells, data, vram);
    core::State v;
    v.back_page = page.page;
    v.scroll_base = page.view.scroll_base;
    v.fine_y = page.view.fine_y;
    v.camera_wrap_col = page.view.wrap_col;
    v.camera_wrap_row = page.view.wrap_row;
    v.shake = page.view.shake;
    copy_view_to_page(v, copy);
    draw_ops(page, data, copy);
    core::State st;
    st.video = &copy;
    st.back_page = page.page;
    draw_status_shown(st, data, status);
    return true;
}

int scene_differs(const core::Video& real, const core::ProgramData& data, std::uint16_t page) {
    auto copy = std::make_unique<core::Video>(real);
    if (!draw_scene(*copy, data, page)) return -2;
    for (int plane = 0; plane < core::Planar::kPlanes; ++plane) {
        for (int i = 0; i < kPageBytes; ++i) {
            const auto at = core::wrap16(page + i);
            if (copy->vram.at(plane, at) != real.vram.at(plane, at)) return plane * kPageBytes + i;
        }
    }
    return -1;
}

}  // namespace systems
