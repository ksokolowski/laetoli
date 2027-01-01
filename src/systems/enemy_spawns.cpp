// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "core/word.hpp"
#include "systems/enemy_records.hpp"
#include "systems/entities.hpp"
#include "systems/level_rules.hpp"

namespace systems {

bool near_view(const core::State& s, std::uint16_t x, std::uint16_t y) {
    const int col = core::sar4(x) - core::as_signed(s.camera_col);
    if (col < -2 - s.spawn_view.left || col > 0x16 + s.spawn_view.right) return false;
    const int row = core::sar4(y) - core::as_signed(s.camera_row);
    return row >= -2 - s.spawn_view.up && row <= 0xd + s.spawn_view.down;
}

namespace {

using core::as_signed;
using core::MapView;
using core::ProgramData;
using core::Records;
using core::State;
using core::wrap16;
using namespace entity;

int byte_signed(std::uint8_t v) { return core::signed_byte(v); }

constexpr std::uint16_t kFallerSide = 0x6bcc;

// cs:7f31: a free slot, filled from its record. Returns the slot, or 0.
std::uint16_t fill_slot(State& s, std::uint16_t record, std::uint8_t record_state) {
    Records& r = s.records;
    const std::uint16_t x = r.w(wrap16(record + kRecordX));
    const std::uint16_t y = r.w(wrap16(record + kRecordY));
    std::uint16_t slot = kEnemies;
    for (int i = 0; i < kEnemyCount && r.w(wrap16(slot + kFrame)) != kNone; ++i) slot = wrap16(slot + kStride);
    if (r.w(wrap16(slot + kFrame)) != kNone) return 0;
    r.set_b(wrap16(slot + 0x10), 0);
    r.set_w(0xa32e, slot);
    r.set_w(slot, x);
    r.set_w(wrap16(slot + kY), y);
    r.set_w(wrap16(slot + kFrame), r.w(wrap16(record + kRecordFrame)));
    r.set_w(wrap16(slot + kSpawn), record);
    r.set_b(wrap16(record + kRecordState), record_state);
    r.set_w(wrap16(slot + kSpeedX), 0);
    r.set_w(wrap16(slot + kSpeedY), 0);
    r.set_b(wrap16(slot + kMode), 0);
    r.set_b(wrap16(slot + kHealth), r.b(wrap16(record + kRecordBaseFlags)));
    return slot;
}

// cs:7ee2 and cs:7f26's shared start.
std::uint16_t place_enemy(State& s, std::uint16_t record, std::uint8_t record_state) {
    if (!near_view(s, s.records.w(wrap16(record + kRecordX)), s.records.w(wrap16(record + kRecordY)))) return 0;
    return fill_slot(s, record, record_state);
}

// cs:8001's count, for a record not yet in play. True once it's run out.
bool waited_to_spawn(Records& r, std::uint16_t record) {
    const std::uint8_t age = core::saturating_inc(r.b(wrap16(record + kRecordAge)));
    r.set_b(wrap16(record + kRecordAge), age);
    return r.b(wrap16(record + 6)) <= (age >> 2);
}

// cs:7e3b: from four rows below the player, upward, a floor with two clear rows above it.
int find_spawn_row(State& s, const ProgramData& data, MapView map, std::uint8_t col) {
    const auto start_row = static_cast<std::uint8_t>(core::sar4(s.player_y) + 4);
    std::uint16_t at = static_cast<std::uint16_t>(start_row << 8 | col);
    const auto limit = static_cast<std::uint16_t>(data.byte(0x2cf5) << 8);
    const auto solid = [&](std::uint16_t cell) { return data.byte(wrap16(kShapeAt + map.at(cell))) != 0; };
    for (int tries = 0xa; tries > 0; --tries) {
        if (at < limit && solid(at) && !solid(wrap16(at - 0x100)) && !solid(wrap16(at - 0x200))) return at >> 8;
        at = wrap16(at - 0x100);
        if (as_signed(at) < 0x300) return -1;
    }
    return -1;
}

// cs:7d9b: appears from the side, on a timer, while the player's in its area.
bool ambush(State& s, const ProgramData& data, MapView map, std::uint16_t record) {
    Records& r = s.records;
    if (rules_of(data).fear_ends_charge && (s.shake_left != 0 || r.w(0xa326) == 3)) return false;
    r.set_b(wrap16(record + kRecordAge), core::saturating_inc(r.b(wrap16(record + kRecordAge))));
    if (r.b(wrap16(record + 6)) > (r.b(wrap16(record + kRecordAge)) >> 2)) return false;
    const auto column = static_cast<std::uint8_t>(core::sar4(s.player_x));
    const auto row = static_cast<std::uint8_t>(core::sar4(s.player_y));
    const auto home_x = r.b(wrap16(record + kRecordX));
    const auto home_y = r.b(wrap16(record + kRecordX + 1));
    if (column < home_x || r.b(wrap16(record + 0xb)) < static_cast<std::uint8_t>(column - home_x)) return false;
    if (row < home_y || r.b(wrap16(record + 0xc)) < static_cast<std::uint8_t>(row - home_y)) return false;
    std::uint16_t slot = kEnemies;
    for (int i = 0; i < kEnemyCount && r.w(wrap16(slot + kFrame)) != kNone; ++i) slot = wrap16(slot + kStride);
    if (r.w(wrap16(slot + kFrame)) != kNone) return false;
    r.set_b(wrap16(slot + 0x10), 0);
    r.set_w(0xa32e, slot);
    const std::uint16_t turn = r.b(0xa341);
    const auto x = wrap16(s.player_x + data.word(wrap16(0xa343 + turn)));
    r.set_w(0xa341, static_cast<std::uint16_t>((turn + 2) & 0xf));
    r.set_w(slot, x);
    r.set_w(wrap16(slot + kSpeedX), as_signed(s.player_x) >= as_signed(x) ? 0 : 0xffff);
    const int found = find_spawn_row(s, data, map, static_cast<std::uint8_t>(core::sar4(x)));
    if (found < 0) return false;
    r.set_w(wrap16(slot + kY), static_cast<std::uint16_t>(found << 4));
    r.set_w(wrap16(slot + kFrame), r.w(wrap16(record + kRecordFrame)));
    r.set_w(wrap16(slot + kSpawn), record);
    r.set_b(wrap16(record + kRecordState), 0x17);
    r.set_b(wrap16(slot + kMode), 0);
    r.set_w(wrap16(slot + kSpeedY), 0);
    r.set_b(wrap16(slot + kHealth), r.b(wrap16(record + kRecordBaseFlags)));
    return true;
}

// cs:7f6c: while the player's in its area, from above and to one side, each side in turn.
bool faller(State& s, std::uint16_t record) {
    Records& r = s.records;
    const auto across = static_cast<std::uint8_t>(core::sar4(s.player_x));
    const auto down = static_cast<std::uint8_t>(core::sar4(s.player_y));
    const std::uint8_t home_x = r.b(wrap16(record + kRecordX));
    const std::uint8_t home_y = r.b(wrap16(record + kRecordX + 1));
    if (across < home_x || r.b(wrap16(record + 0xb)) < static_cast<std::uint8_t>(across - home_x)) return false;
    if (down < home_y || r.b(wrap16(record + 0xc)) < static_cast<std::uint8_t>(down - home_y)) return false;
    std::uint16_t slot = kEnemies;
    for (int i = 0; i < kEnemyCount && r.w(wrap16(slot + kFrame)) != kNone; ++i) slot = wrap16(slot + kStride);
    if (r.w(wrap16(slot + kFrame)) != kNone) return false;
    r.set_b(wrap16(slot + 0x10), 0);
    r.set_w(0xa32e, slot);
    const std::uint8_t side = r.b(kFallerSide) ^ 1;
    r.set_b(kFallerSide, side);
    r.set_w(slot, wrap16(s.player_x + (side != 0 ? -0xc0 : 0xc0)));
    r.set_w(wrap16(slot + kY), wrap16(s.player_y - 0xb0));
    r.set_w(wrap16(slot + kFrame), r.w(wrap16(record + kRecordFrame)));
    r.set_w(wrap16(slot + kSpawn), record);
    r.set_b(wrap16(record + kRecordState), 7);
    r.set_b(wrap16(slot + kMode), 0);
    r.set_w(wrap16(slot + kSpeedY), 0);
    r.set_w(wrap16(slot + kSpeedX), 0);
    r.set_b(wrap16(slot + kHealth), r.b(wrap16(record + kRecordBaseFlags)));
    return true;
}

// cs:7d6e: near the view, on a timer, a little above its place.
bool popper(State& s, std::uint16_t record) {
    Records& r = s.records;
    if (!waited_to_spawn(r, record)) return false;
    const std::uint16_t slot = place_enemy(s, record, 0x37);
    if (slot == 0) return false;
    r.set_w(wrap16(slot + kY), wrap16(r.w(wrap16(slot + kY)) - (scatter_random(r) & 0x3f)));
    return true;
}

// cs:7d1b: with the player below its height, and close enough across, or far enough down when closer still. Not near the view: it crosses into it.
bool crosser(State& s, std::uint16_t record) {
    Records& r = s.records;
    const std::uint16_t y = r.w(wrap16(record + kRecordY));
    if (as_signed(s.player_y) <= as_signed(y)) return false;
    const int across_signed = as_signed(wrap16(r.w(wrap16(record + kRecordX)) - s.player_x));
    const int across = as_signed(wrap16(across_signed < 0 ? -across_signed : across_signed));
    if (across >= 0x280) return false;
    if (across < 0x140) {
        const int down = as_signed(wrap16(s.player_y - y));
        if (down >= 0x168 || down <= 0xb4) return false;
    }
    if (!waited_to_spawn(r, record)) return false;
    if (fill_slot(s, record, 0x8f) == 0) return false;
    r.set_b(wrap16(record + kRecordAge), 0);
    return true;
}

// The table at cs:6ac3. True if a new enemy came of it.
Step spawn_record(State& s, const ProgramData& data, MapView map, std::uint16_t record, bool& spawned) {
    Records& r = s.records;
    const std::uint8_t kind = r.b(wrap16(record + kRecordKind)) & 0x7f;
    spawned = false;
    switch (kind) {
        case 0: spawned = faller(s, record); break;
        case 1: spawned = place_enemy(s, record, 0x17) != 0; break;
        case 2: spawned = place_enemy(s, record, 5) != 0; break;
        case 3: spawned = place_enemy(s, record, 0x37) != 0; break;  // cs:7ed8
        case 4:
            spawned = place_enemy(s, record, 0x17) != 0;
            if (spawned) {
                r.set_b(wrap16(record + kRecordState), 5);
                r.set_b(wrap16(record + 0xf), 0);
                r.set_b(wrap16(record + 0x10), 0);
            }
            break;
        case 5: case 6: case 7: case 8:
            spawned = place_enemy(s, record, 0x17) != 0;
            if (spawned) r.set_b(wrap16(record + kRecordState), 5);
            break;
        case 9: {
            r.set_b(wrap16(record + 0x11), 0);
            const std::uint8_t before = r.b(wrap16(record + kRecordState));
            spawned = place_enemy(s, record, 0x17) != 0;
            if (spawned) {
                std::uint8_t state = before | 5;
                if (rules_of(data).pacers_flagged) state |= 0x80;
                r.set_b(wrap16(record + kRecordState), state);
            }
            break;
        }
        case 0xa: spawned = ambush(s, data, map, record); break;
        case 0xb: spawned = popper(s, record); break;
        case 0xc: spawned = crosser(s, record); break;
        default: return not_written(s, 0x6ac3);
    }
    return Step::Done;
}

// cs:6959: a new enemy's animation comes from the table at ds:a86f.
void point_at_animation(State& s, const ProgramData& data, std::uint16_t record) {
    const std::uint16_t frame = wrap16(s.records.w(wrap16(record + kRecordFrame)) - 0x138);
    const std::uint16_t kind = s.records.b(wrap16(record + kRecordKind)) & 0x7f;
    std::uint16_t t = 0xa86f;
    do {
        do {
            t = wrap16(t + 2);
        } while (data.word(t) != 0x7d01);
    } while (data.word(wrap16(t + 2)) != kind);
    t = wrap16(t + 4);
    while (data.word(t) != frame) t = wrap16(t + 2);
    s.records.set_w(wrap16(s.records.w(0xa32e) + kAnim), t);
}

}  // namespace

Step spawn_enemies(State& s, const ProgramData& data, MapView map) {
    Records& r = s.records;
    for (std::uint16_t record = kSpawnRecords; r.b(record) < 0x32; record = wrap16(record + byte_signed(r.b(record)))) {
        if (r.w(wrap16(record + kRecordFrame)) == kNone || (r.b(wrap16(record + kRecordState)) & kStateActive) != 0) continue;
        if (data.byte(core::place::kDifficulty) != 1 && (r.b(wrap16(record + kRecordKind)) & 0x80) != 0) continue;
        bool spawned = false;
        if (spawn_record(s, data, map, record, spawned) == Step::NotWritten) return Step::NotWritten;
        if (spawned) point_at_animation(s, data, record);
    }
    return Step::Done;
}


}  // namespace systems
