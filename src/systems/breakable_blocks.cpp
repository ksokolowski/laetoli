// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski

#include "core/word.hpp"
#include "systems/contact_parts.hpp"
#include "systems/draw_tiles.hpp"
#include "systems/entities.hpp"
#include "systems/level_rules.hpp"
#include "systems/player_motion.hpp"

namespace systems {
namespace {

using core::as_signed;
using core::MapView;
using core::ProgramData;
using core::Records;
using core::State;
using core::wrap16;
using namespace entity;

constexpr std::uint16_t kBreakables = 0x8c8d;  // 0x50 of 5 bytes: count and flags at +2, the map offset at +3
constexpr int kBreakableCount = 0x50;
constexpr std::uint16_t kBreakSeen = 0xa2a8;
constexpr std::uint16_t kLastBreakFrame = 0xa33c;

constexpr std::uint8_t kWallClass = 0x40;

int abs_of(int v) { return v < 0 ? -v : v; }

// cs:8bf6
void burst_at_map(Records& r, std::uint16_t map_at) {
    r.set_w(kBurstX, static_cast<std::uint16_t>((map_at & 0xff) << 4));
    r.set_w(kBurstY, static_cast<std::uint16_t>((map_at >> 8) << 4));
}

// cs:8b77: the tile's gone for good, and its map cell returns.
void clear_breakable(State& s, const ProgramData& data, MapView map, std::uint16_t breakable) {
    Records& r = s.records;
    r.set_w(0x2a76, wrap16(r.w(0x2a76) + 1));
    const std::uint16_t at = r.w(wrap16(breakable + 3));
    r.set_w(wrap16(breakable + 3), kNone);
    const std::uint8_t tile = r.b(wrap16(breakable + 1));
    map.set(at, tile);
    if (draw_changed_tile(s, data, tile, at)) {
        s.tiles_animate = 1;
        s.redraw_all = 1;
        s.redraw_marker = 0x55aa;
    }
}

struct BreakResult {
    Step step;
    bool broke;
};

// cs:8a5a: the weapon hits a breakable tile.
BreakResult hit_breakable(State& s, const ProgramData& data, MapView map, std::uint16_t breakable) {
    Records& r = s.records;
    const std::uint16_t at = r.w(wrap16(breakable + 3));
    drop_trail_marker_at(s, static_cast<std::uint16_t>(((at & 0xff) << 4) + 8), static_cast<std::uint16_t>(((at >> 8) << 4) + 0xc));
    const std::uint8_t count = r.b(wrap16(breakable + 2));
    if ((count & 0x80) != 0) {
        const auto left = static_cast<std::uint8_t>(count - 1);
        r.set_b(wrap16(breakable + 2), left);
        if ((left & 0x80) != 0) return {Step::Done, true};
        burst_at_map(r, at);
        std::uint8_t kind = 0;
        do {
            kind = scatter_random(r) & 7;
        } while (kind == 0);
        r.set_w(kBurstKind, static_cast<std::uint16_t>(kind + 0x6e));
        r.set_w(kBurstY, wrap16(r.w(kBurstY) - 0x70));
        burst_pickups(s, 1, 0, 0);
        clear_breakable(s, data, map, breakable);
        return {Step::Done, true};
    }
    const int since = as_signed(wrap16(s.frame_count - r.w(kLastBreakFrame)));
    if (abs_of(since) < 6) return {Step::Done, false};
    r.set_w(kLastBreakFrame, s.frame_count);
    burst_at_map(r, at);
    const std::uint16_t speed = (s.facing_word & 0x8000) != 0 ? 0x30 : 0xffd0;
    std::uint8_t now = count;
    if ((count & 0x40) == 0) {
        r.set_w(kBurstKind, random_gem(r));
        burst_pickups(s, 1, speed, 0xff90);
    } else if (count == 0x40) {  // cs:8ae0: the last blow scatters rubble and more
        now = 0;
        r.set_b(wrap16(breakable + 2), 0);
        const LevelRules rules = rules_of(data);
        r.set_w(kBurstKind, rules.rubble);
        burst_pickups(s, 2, 0x20, 0xffd0);
        r.set_w(kBurstKind, rules.last_blow_kind);
        burst_pickups(s, rules.last_blow_count, speed, 0xff90);
    } else {  // cs:8b19
        r.set_w(kBurstKind, rules_of(data).rubble);
        burst_pickups(s, 4, 0x30, 0xffa0);
    }
    r.set_b(wrap16(breakable + 2), static_cast<std::uint8_t>(now - 1));
    if (now != 0) return {Step::Done, false};
    clear_breakable(s, data, map, breakable);
    return {Step::Done, true};
}

bool next_to(std::uint16_t a, std::uint16_t b) {
    const int dc = abs_of(static_cast<std::int8_t>(static_cast<std::uint8_t>(a) - static_cast<std::uint8_t>(b)));
    const int dr = abs_of(static_cast<std::int8_t>(static_cast<std::uint8_t>(a >> 8) - static_cast<std::uint8_t>(b >> 8)));
    return dc <= 1 && dr <= 1;
}

// cs:8a00: a break spreads to neighbours, and theirs, with the places still to look around on the stack.
void spread_break(State& s, const ProgramData& data, MapView map, std::uint16_t broken) {
    Records& r = s.records;
    for (int i = 0; i < kBreakableCount; ++i) r.set_b(static_cast<std::uint16_t>(kBreakSeen + i), 0);
    std::array<std::uint16_t, kBreakableCount> waiting{};
    std::size_t count = 0;
    for (;;) {
        for (int i = 0; i < kBreakableCount; ++i) {
            const auto b = static_cast<std::uint16_t>(kBreakables + i * 5);
            const std::uint16_t at = r.w(wrap16(b + 3));
            const auto seen = static_cast<std::uint16_t>(kBreakSeen + i);
            if (at == kNone || at == broken || !next_to(at, broken) || r.b(seen) != 0) continue;
            r.set_b(seen, 1);
            waiting[count++] = at;
            clear_breakable(s, data, map, b);
        }
        if (count == 0) return;
        broken = waiting[--count];
    }
}

}  // namespace

std::uint16_t random_gem(core::Records& r) {
    std::uint8_t pick = 0;
    do {
        pick = scatter_random(r) & 0x7f;
    } while (pick >= 0x5f);
    return static_cast<std::uint16_t>(pick + 0x2080);
}

Step weapon_on_breakables(State& s, const ProgramData& data, MapView map, std::uint16_t hitter, bool& hit) {
    Records& r = s.records;
    hit = false;
    const SpriteBox box = hitter_box(s, hitter);
    const int col = core::sar4(box.x);
    const auto y = wrap16(box.y - 0x10);
    for (int i = 0; i < kBreakableCount; ++i) {
        const auto b = static_cast<std::uint16_t>(kBreakables + i * 5);
        const std::uint16_t at = r.w(wrap16(b + 3));
        if (at == kNone) continue;
        const auto dc = static_cast<std::int8_t>(static_cast<std::uint8_t>(at) - static_cast<std::uint8_t>(col));
        if (abs_of(dc) > 1) continue;
        if (abs_of(as_signed(wrap16(((at >> 8) << 4) - y))) >= 0x10) continue;
        take_hitter(s, hitter);
        const BreakResult result = hit_breakable(s, data, map, b);
        if (result.step == Step::NotWritten) return Step::NotWritten;
        if (!result.broke) continue;
        hit = true;
        spread_break(s, data, map, at);
        return Step::Done;
    }
    return Step::Done;
}


std::vector<std::uint16_t> hidden_spots(const State& s) {
    std::vector<std::uint16_t> spots;
    for (int i = 0; i < kBreakableCount; ++i) {
        const auto breakable = static_cast<std::uint16_t>(kBreakables + i * 5);
        const std::uint16_t at = s.records.w(wrap16(breakable + 3));
        const std::uint8_t count = s.records.b(wrap16(breakable + 2));
        const bool hidden = (count & 0x80) != 0 || ((count & kWallClass) == 0 && count != 0);
        if (at != kNone && hidden) spots.push_back(at);
    }
    return spots;
}

}  // namespace systems
