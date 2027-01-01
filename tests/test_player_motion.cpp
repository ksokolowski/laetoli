// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
// The comparison with the original proves these routines (docs/METHOD.md). These hold the engine's own edges, on made-up tables.
#include <array>
#include <memory>

#include "core/video.hpp"
#include "doctest.h"
#include "systems/draw_frame.hpp"
#include "systems/entities.hpp"
#include "systems/player_motion.hpp"

namespace {

std::array<std::uint8_t, 0x10000> blank_program() {
    std::array<std::uint8_t, 0x10000> bytes{};
    return bytes;
}

core::MapView blank_map() {
    static std::array<std::uint8_t, 0x10000> tiles{};
    return core::MapView(tiles.data());
}

}  // namespace

TEST_CASE("the trail cursor counts down and wraps to the last slot") {
    const auto bytes = blank_program();
    core::State s{};
    s.on_platform = 1;
    s.speed_x = 0x20;
    s.player_x = 7;
    s.trail_next = 0;
    CHECK(systems::on_ground(s, core::ProgramData(bytes.data()), blank_map(), 0) == systems::Step::Done);
    CHECK(s.trail[0].x == 7);
    CHECK(s.trail[0].kind == 0x35);
    CHECK(s.trail_next == s.trail.size() - 1);
}

TEST_CASE("a life is added up to 99, and above that is the original's trap, not written") {
    core::State s{};
    s.records.set_b(0x27d8, 0x62);
    CHECK(systems::gain_life(s) == systems::Step::Done);
    CHECK(s.records.b(0x27d8) == 0x63);
    CHECK(systems::gain_life(s) == systems::Step::Done);
    CHECK(s.records.b(0x27d8) == 0x63);
    s.records.set_b(0x27d8, 0x64);
    CHECK(systems::gain_life(s) == systems::Step::NotWritten);
    CHECK(s.stopped_at == 0x65e3);
}

TEST_CASE("a frame number past the sprite table draws nothing, and doesn't throw") {
    static const auto program = blank_program();
    const core::ProgramData data(program.data());
    auto video = std::make_unique<core::Video>();
    video->sprite_at.assign(1, 0);
    const systems::SpriteDraw past{};
    systems::SpriteDraw sprite = past;
    sprite.frame = 0x1651;
    CHECK_NOTHROW(systems::draw_sprite(*video, data, 0, sprite));
}

TEST_CASE("a level's opening shows its steps and leaves the page as it was") {
    const auto video = std::make_unique<core::Video>();
    core::State s{};
    s.video = video.get();
    s.front_page = 0;
    s.back_page = 0x2000;
    for (int plane = 0; plane < core::Planar::kPlanes; ++plane) {
        for (int i = 0; i < 8000; ++i) {
            video->vram.at(plane, static_cast<std::uint16_t>(i)) = static_cast<std::uint8_t>(i + plane);
            video->vram.at(plane, static_cast<std::uint16_t>(0x2000 + i)) = static_cast<std::uint8_t>(i + plane);
        }
    }
    int shown = 0;
    bool started_black = false;
    s.show_page = [&](double) {
        if (shown == 0) started_black = video->vram.at(0, 0x28 * 100) == 0;
        ++shown;
    };
    systems::open_level_view(s);
    CHECK(shown == systems::kRevealSteps);
    CHECK(started_black);
    bool whole = true;
    for (int plane = 0; plane < core::Planar::kPlanes; ++plane) {
        for (int i = 0; i < 8000; ++i) whole = whole && video->vram.at(plane, static_cast<std::uint16_t>(i)) == static_cast<std::uint8_t>(i + plane);
    }
    CHECK(whole);
}

TEST_CASE("a level's opening is nothing without a window") {
    const auto video = std::make_unique<core::Video>();
    core::State s{};
    s.video = video.get();
    video->vram.at(0, 0) = 7;
    systems::open_level_view(s);
    CHECK(video->vram.at(0, 0) == 7);
}
