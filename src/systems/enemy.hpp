// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstdint>

#include "core/map.hpp"
#include "core/program_data.hpp"
#include "core/state.hpp"
#include "core/word.hpp"
#include "systems/entities.hpp"
#include "systems/enemy_records.hpp"

namespace systems {

// A live enemy's slot, and the record it came from.
struct Enemy {
    Enemy(core::State& state, const core::ProgramData& tables, core::MapView level_map, std::uint16_t slot) : s(state), data(tables), map(level_map), at(slot) {}

    core::State& s;
    const core::ProgramData& data;
    core::MapView map;
    std::uint16_t at;

    core::Records& r() const { return s.records; }
    std::uint16_t spawn() const { return r().w(core::wrap16(at + entity::kSpawn)); }
    std::uint16_t x() const { return r().w(at); }
    std::uint16_t y() const { return r().w(core::wrap16(at + entity::kY)); }
    std::uint16_t vx() const { return r().w(core::wrap16(at + entity::kSpeedX)); }
    std::uint16_t vy() const { return r().w(core::wrap16(at + entity::kSpeedY)); }
    void set_x(std::uint16_t v) const { r().set_w(at, v); }
    void set_y(std::uint16_t v) const { r().set_w(core::wrap16(at + entity::kY), v); }
    void set_vx(std::uint16_t v) const { r().set_w(core::wrap16(at + entity::kSpeedX), v); }
    void set_vy(std::uint16_t v) const { r().set_w(core::wrap16(at + entity::kSpeedY), v); }
    std::uint8_t mode() const { return r().b(core::wrap16(at + entity::kMode)); }
    void set_mode(std::uint8_t v) const { r().set_b(core::wrap16(at + entity::kMode), v); }
    std::uint8_t sb(std::uint16_t f) const { return r().b(core::wrap16(spawn() + f)); }
    void set_sb(std::uint16_t f, std::uint8_t v) const { r().set_b(core::wrap16(spawn() + f), v); }
    std::uint16_t sw(std::uint16_t f) const { return r().w(core::wrap16(spawn() + f)); }
    void set_sw(std::uint16_t f, std::uint16_t v) const { r().set_w(core::wrap16(spawn() + f), v); }
};

inline int byte_signed(std::uint8_t v) { return core::signed_byte(v); }
inline int abs_of(std::uint16_t v) { const int i = core::as_signed(v); return i < 0 ? -i : i; }

void dying(const Enemy& e);
void unload_if_far(const Enemy& e, std::uint16_t x, std::uint16_t y);

void crosser(const Enemy& e);
void popper(const Enemy& e);
void hoverer(const Enemy& e);

}  // namespace systems
