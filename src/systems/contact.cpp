// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski

#include "core/word.hpp"
#include "systems/contact_parts.hpp"
#include "systems/life_lost.hpp"
#include "systems/entities.hpp"
#include "systems/player_tiles.hpp"
#include "systems/sound.hpp"

namespace systems {
namespace {

using core::as_signed;
using core::MapView;
using core::ProgramData;
using core::Records;
using core::State;
using core::wrap16;
using namespace entity;

SpriteBox box_of(const Records& r, std::uint16_t at) { return {r.w(at), r.w(wrap16(at + kY)), r.w(wrap16(at + kFrame)), false}; }
SpriteBox box_of_player(const State& s) { return {s.player_x, s.player_y, s.sprite_frame, true}; }

// cs:8c21. True if the weapon struck an enemy.
bool weapon_on_enemies(State& s, const ProgramData& data, std::uint16_t hitter) {
    Records& r = s.records;
    for (int i = 0; i < kEnemyCount; ++i) {
        const auto e = static_cast<std::uint16_t>(kEnemies + i * kStride);
        if (r.w(wrap16(e + kFrame)) == kNone || r.b(wrap16(e + kMode)) == 0xff) continue;
        if ((r.b(wrap16(r.w(wrap16(e + kSpawn)) + 4)) & 0x10) != 0) continue;
        if (!sprites_overlap(s, data, hitter_box(s, hitter), box_of(r, e))) continue;
        r.set_b(wrap16(e + kFlags), r.b(wrap16(e + kFlags)) | 0x40);
        const std::uint8_t health = r.b(wrap16(e + kHealth));
        r.set_b(wrap16(e + kHealth), static_cast<std::uint8_t>(health - s.weapon_reach));
        if (health < s.weapon_reach) {
            play_sound(s, data, 2);
            kill_enemy(s, data, e, static_cast<std::uint8_t>(hitter_frame(s, hitter) >> 8));
        } else {
            r.set_w(e, wrap16(r.w(e) - (as_signed(r.w(wrap16(e + kSpeedX))) >> 2)));
        }
        take_hitter(s, hitter);
        return true;
    }
    return false;
}

// cs:83d8: a hurt, from an enemy. True if the player died, which isn't written.
Step hurt_by(State& s, const ProgramData& data, std::uint16_t enemy) {
    Records& r = s.records;
    play_sound(s, data, 9);
    const std::uint16_t spawn = r.w(wrap16(enemy + kSpawn));
    r.set_b(wrap16(spawn + 4), r.b(wrap16(spawn + 4)) & 0xfe);
    s.move_override = 0x2c;
    s.attacking = 0;
    s.speed_y = 0xff80;
    s.speed_x = wrap16(-(s.speed_x << 2));
    s.gliding = 0;
    const bool had_glider = s.has_glider != 0;
    s.has_glider = 0;
    if (had_glider || s.cheat.spares()) return Step::Done;
    r.set_b(kEnergy, static_cast<std::uint8_t>(r.b(kEnergy) - 1));
    if ((r.b(kEnergy) & 0x80) != 0) lose_life(s);
    return Step::Done;
}

// cs:8348: a stomp bounces, and scores rise with each one.
void stomp(State& s, const ProgramData& data, std::uint16_t enemy) {
    Records& r = s.records;
    play_sound(s, data, 3);
    const std::uint8_t count = r.b(wrap16(enemy + 0x10));
    const auto step = static_cast<std::uint8_t>(count >> 2);
    if (step != 0xb) {
        r.set_b(wrap16(enemy + 0x10), static_cast<std::uint8_t>(count + 4));
        const auto next = static_cast<std::uint8_t>(step + 1);
        if ((next & 1) == 0) add_effect(s, data, s.player_x, s.player_y, data.word(wrap16(0xa3e5 + next)));
    }
    s.speed_y = s.input_up != 0 ? 0xff20 : 0xffc0;
    s.falling_frames = 0;
    s.player_y = wrap16(s.player_y - s.overlap_depth);
}

// cs:80cb: on to the dying animation.
void anim_to_dying(const ProgramData& data, Records& r, std::uint16_t enemy) {
    std::uint16_t a = r.w(wrap16(enemy + kAnim));
    do {
        a = wrap16(a + 2);
    } while (data.word(a) != 0x7d00);
    r.set_w(wrap16(enemy + kAnim), wrap16(a + 2));
}

// The third blow from the glider: it's knocked away by how fast the player came.
void knocked_out_by_glider(State& s, const ProgramData& data, std::uint16_t enemy) {
    Records& r = s.records;
    r.set_b(wrap16(enemy + kMode), 0xff);
    anim_to_dying(data, r, enemy);
    const std::uint16_t spawn = r.w(wrap16(enemy + kSpawn));
    r.set_b(wrap16(spawn + 4), r.b(wrap16(spawn + 4)) & 0xf7);
    r.set_w(wrap16(enemy + kSpeedY), 0xff38);
    const int speed = as_signed(s.speed_y) < 0 ? -as_signed(s.speed_y) : as_signed(s.speed_y);
    r.set_w(wrap16(enemy + kSpeedX), wrap16((as_signed(r.w(enemy)) > as_signed(s.player_x) ? speed : -speed) * 3));
}

// cs:82f0: gliding down on an enemy takes three to kill it. Only a dive comes fast enough to hurt.
void stomp_from_glider(State& s, const ProgramData& data, std::uint16_t enemy) {
    Records& r = s.records;
    if (as_signed(s.speed_y) > 0x20) {
        const std::uint8_t count = r.b(wrap16(enemy + 0x10)) & 3;
        add_effect(s, data, s.player_x, s.player_y, static_cast<std::uint16_t>(count * 2 + 0x52));
        r.set_b(wrap16(enemy + kFlags), r.b(wrap16(enemy + kFlags)) | 0x40);
        if (count == 2) {
            knocked_out_by_glider(s, data, enemy);
            return;
        }
        r.set_b(wrap16(enemy + 0x10), static_cast<std::uint8_t>(r.b(wrap16(enemy + 0x10)) + 1));
    }
    s.speed_y = 0xffa0;
    s.falling_frames = 0;
    s.player_y = wrap16(s.player_y - s.overlap_depth);
}

// True if this enemy ended the routine, as a stomp or hurt does.
Step against_enemy(State& s, const ProgramData& data, std::uint16_t enemy, bool& done) {
    Records& r = s.records;
    done = false;
    if (r.w(wrap16(enemy + kFrame)) == kNone || (r.b(wrap16(enemy + kFlags)) & 0x20) == 0) return Step::Done;
    if ((r.b(wrap16(r.w(wrap16(enemy + kSpawn)) + 4)) & 0x10) != 0 || r.b(wrap16(enemy + kMode)) == 0xff) return Step::Done;
    if (!sprites_overlap(s, data, box_of_player(s), box_of(r, enemy))) return Step::Done;
    if (s.invincible_left != 0) {
        kill_enemy(s, data, enemy, static_cast<std::uint8_t>(s.sprite_frame >> 8));
        return Step::Done;
    }
    const bool hurts = s.overlap_seen == 0 || (s.speed_y & 0x8000) != 0;
    if (hurts && s.cheat.passes_over()) return Step::Done;  // and on to whatever else is touched
    done = true;
    if (hurts) return hurt_by(s, data, enemy);
    if (s.gliding != 0) {
        stomp_from_glider(s, data, enemy);
    } else {
        stomp(s, data, enemy);
    }
    return Step::Done;
}

}  // namespace

std::uint16_t hitter_frame(const State& s, std::uint16_t slot) { return slot == kWeaponSlot ? s.weapon_frame : s.records.w(wrap16(slot + kFrame)); }

SpriteBox hitter_box(const State& s, std::uint16_t slot) {
    if (slot == kWeaponSlot) return {s.weapon_x, s.weapon_y, s.weapon_frame, false};
    return box_of(s.records, slot);
}

void take_hitter(State& s, std::uint16_t slot) {
    if (slot == kWeaponSlot) {
        s.weapon_frame = kNone;
    } else {
        s.records.set_w(wrap16(slot + kFrame), kNone);
    }
}

void kill_enemy(State& s, const ProgramData& data, std::uint16_t enemy, std::uint8_t hitter_flags) {
    Records& r = s.records;
    const std::uint16_t spawn = r.w(wrap16(enemy + kSpawn));
    const auto kind = static_cast<std::uint16_t>(static_cast<std::int8_t>(r.b(wrap16(spawn + 8))) + 0x4a);
    const int pops = data.byte(wrap16(0xa3f1 + ((r.b(wrap16(enemy + 0x10)) >> 3) & 7)));
    std::uint16_t x = r.w(enemy);
    std::uint16_t y = r.w(wrap16(enemy + kY));
    for (int left = pops; left > 0; --left) {
        add_effect(s, data, x, y, kind);
        const std::uint16_t last = r.w(kLastEffect);
        r.set_w(wrap16(last + kAnim), wrap16(r.w(wrap16(last + kAnim)) - left * 4));
        y = wrap16(y + 7);
        x = wrap16(x + 9);
    }
    r.set_b(wrap16(enemy + kMode), 0xff);
    if ((r.b(wrap16(spawn + 4)) & 1) == 0) {
        r.set_w(kBurstX, r.w(enemy));
        r.set_w(kBurstY, r.w(wrap16(enemy + kY)));
        r.set_w(kBurstKind, 0x2046);
        burst_pickups(s, 6, 0x30, 0xff80);
        return;
    }
    anim_to_dying(data, r, enemy);
    const std::uint8_t state = r.b(wrap16(spawn + 4));
    if ((state & 0xc8) != 0x88) r.set_b(wrap16(spawn + 4), state & 0xf7);
    const int power = s.weapon_reach > 0x19 ? 0x19 : s.weapon_reach;
    const int up = -power * 8;
    r.set_w(wrap16(enemy + kSpeedY), wrap16(up));
    const int away = up >> 1;
    r.set_w(wrap16(enemy + kSpeedX), wrap16((hitter_flags & 0x80) != 0 ? away : -away));
}

Step weapon_hits(State& s, const ProgramData& data, MapView map) {
    s.overlap_for_weapon = 1;
    for (int i = 0; i < kThrownCount; ++i) {
        const auto slot = static_cast<std::uint16_t>(kThrownSlots + i * kStride);
        if (hitter_frame(s, slot) == kNone || weapon_on_enemies(s, data, slot)) continue;
        bool broke = false;
        if (weapon_on_breakables(s, data, map, slot, broke) == Step::NotWritten) return Step::NotWritten;
    }
    if (s.has_glider == 0 && s.weapon_frame != kNone) {
        bool hit = weapon_on_enemies(s, data, kWeaponSlot);
        if (!hit && weapon_on_breakables(s, data, map, kWeaponSlot, hit) == Step::NotWritten) return Step::NotWritten;
        if (hit && s.speed_y != 0) s.speed_y = 0xffb0;
    }
    s.overlap_for_weapon = 0;
    return Step::Done;
}

Step player_contact(State& s, const ProgramData& data) {
    Records& r = s.records;
    if (s.move_override == 0) {
        for (int i = 0; i < kEnemyCount; ++i) {
            bool done = false;
            const auto e = static_cast<std::uint16_t>(kEnemies + i * kStride);
            if (against_enemy(s, data, e, done) == Step::NotWritten) return Step::NotWritten;
            if (done) return Step::Done;
        }
    }
    for (int i = 0; i < kPickupCount; ++i) {
        const auto p = static_cast<std::uint16_t>(kPickups + i * kStride);
        if (r.w(wrap16(p + kFrame)) == kNone || as_signed(r.w(wrap16(p + kAnim))) > 0xbc || (r.b(wrap16(p + kFlags)) & 0x20) == 0) continue;
        if (!sprites_overlap(s, data, box_of(r, p), box_of_player(s))) continue;
        const std::uint16_t kind = r.w(wrap16(p + kFrame)) & 0x1fff;
        if (is_scenery_pickup(kind)) continue;
        r.set_w(kBurstKind, r.w(wrap16(p + kFrame)));
        r.set_w(wrap16(p + kFrame), kNone);
        bool ended = false;
        if (take_pickup(s, data, p, kind, ended) == Step::NotWritten) return Step::NotWritten;
        if (ended) return Step::Done;
    }
    return Step::Done;
}

}  // namespace systems

