// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski

#include "core/word.hpp"
#include "systems/contact_parts.hpp"
#include "systems/entities.hpp"
#include "systems/level_rules.hpp"
#include "systems/life_lost.hpp"
#include "systems/sound.hpp"

namespace systems {
namespace {

using core::as_signed;
using core::ProgramData;
using core::Records;
using core::State;
using core::wrap16;
using namespace entity;

void clear_bonus_of(Records& r, std::uint16_t pickup) {
    const std::uint16_t bonus = r.w(wrap16(pickup + 9));
    if (bonus != kNone) r.set_w(wrap16(bonus + 4), kNone);
}

// cs:85b6: a gem or food, counted, with its score.
void take_counted(State& s, const ProgramData& data, std::uint16_t pickup, std::uint16_t kind) {
    Records& r = s.records;
    const auto index = static_cast<std::uint16_t>(kind - 0x39);
    r.set_b(wrap16(0x6c12 + index), static_cast<std::uint8_t>(r.b(wrap16(0x6c12 + index)) + 1));
    r.set_w(0x6c9e, wrap16(r.w(0x6c9e) + 1));
    if (r.w(wrap16(pickup + 9)) != kNone) r.set_w(0x2a7a, wrap16(r.w(0x2a7a) + 1));
    add_effect(s, data, r.w(pickup), r.w(wrap16(pickup + kY)), static_cast<std::uint16_t>(data.byte(wrap16(0xa375 + index)) + 0x4a), pickup);
}

// cs:85da: the small things, every sixth giving energy back.
void take_small(State& s, const ProgramData& data, std::uint16_t pickup) {
    Records& r = s.records;
    play_sound(s, data, 8);
    clear_bonus_of(r, pickup);
    r.set_b(0x6bc9, static_cast<std::uint8_t>(r.b(0x6bc9) + 1));
    if (r.b(0x6bc9) < 6 || r.b(kEnergy) == 3) return;
    r.set_b(kEnergy, static_cast<std::uint8_t>(r.b(kEnergy) + 1));
    r.set_b(0x6bc9, 0);
    add_effect(s, data, r.w(pickup), r.w(wrap16(pickup + kY)), 0xe2, pickup);
}

// cs:8582: bouncing fruit: it may take another bounce.
void take_bouncer(State& s, const ProgramData& data, std::uint16_t pickup, std::uint16_t kind) {
    Records& r = s.records;
    play_sound(s, data, 4);
    if (as_signed(r.w(wrap16(pickup + 0xe))) < 0x80) {
        take_counted(s, data, pickup, kind);
        return;
    }
    r.set_w(wrap16(pickup + 0xe), wrap16(-r.w(wrap16(pickup + 0xe))));
    std::uint16_t speed = 0x20;
    if ((scatter_random(r) & 1) != 0) {
        speed = 0xffe0;
        s.shake_left = 7;
    }
    r.set_w(wrap16(pickup + 6), speed);
    r.set_w(wrap16(pickup + kFrame), r.w(kBurstKind));
}

// cs:867e: all the energy flies out as bones, from over the player's head.
void scatter_energy(State& s) {
    if (s.cheat.spares()) return;
    Records& r = s.records;
    r.set_w(kBurstX, s.player_x);
    r.set_w(kBurstY, wrap16(s.player_y - 0x30));
    const int count = 6 * r.b(kEnergy) + r.b(0x6bc9);
    if (static_cast<std::uint8_t>(count) == 0) return;
    r.set_b(kEnergy, 0);
    r.set_b(0x6bc9, 0);
    r.set_w(kBurstKind, 0x2046);
    burst_pickups(s, count, 0x30, 0xff80);
}

// cs:8618: a shot from level 10's enemy. A blow, with one energy's worth flying out, and it flies on.
void take_hurting_shot(State& s, const ProgramData& data) {
    Records& r = s.records;
    if (s.cheat.passes_over()) return;
    if (r.b(kEnergy) < 1) {
        lose_life(s);
        return;
    }
    play_sound(s, data, 1);
    s.move_override = 0x2c;
    s.ground_anim = 0;
    s.move_anim = 8;
    if (s.cheat.spares()) return;
    const auto left = static_cast<std::uint8_t>(r.b(kEnergy) - 1);
    r.set_b(kEnergy, 1);
    scatter_energy(s);
    r.set_b(kEnergy, left);
}

// cs:864f: a gem that isn't: the player's thrown back and loses all its energy.
void take_trap(State& s, const ProgramData& data, std::uint16_t pickup) {
    play_sound(s, data, 1);
    if (!s.cheat.passes_over()) {
        s.move_override = 0x2c;
        s.ground_anim = 0;
        s.move_anim = 8;
        scatter_energy(s);
    }
    s.shake_left = 7;
    add_effect(s, data, s.records.w(pickup), s.records.w(wrap16(pickup + kY)), 0xe4, pickup);
}

// cs:86b7: everything on the screen dies.
void take_bomb(State& s, const ProgramData& data, std::uint16_t pickup) {
    Records& r = s.records;
    play_sound(s, data, 0);
    for (int i = 0; i < kEnemyCount; ++i) {
        const auto e = static_cast<std::uint16_t>(kEnemies + i * kStride);
        if (r.w(wrap16(e + kFrame)) == kNone || (r.b(wrap16(r.w(wrap16(e + kSpawn)) + 4)) & 0x10) != 0 || (r.b(wrap16(e + kFlags)) & 0x20) == 0) continue;
        kill_enemy(s, data, e, r.b(wrap16(pickup + kFlags)));
    }
    s.shake_left = 9;
    add_effect(s, data, r.w(pickup), r.w(wrap16(pickup + kY)), 0xe6, pickup);
}

// cs:870a: the enemies on the screen go, each leaving gems.
void take_second_bomb(State& s, const ProgramData& data, std::uint16_t pickup) {
    Records& r = s.records;
    play_sound(s, data, 0);
    for (int i = 0; i < kEnemyCount; ++i) {
        const auto e = static_cast<std::uint16_t>(kEnemies + i * kStride);
        if (r.w(wrap16(e + kFrame)) == kNone || (r.b(wrap16(r.w(wrap16(e + kSpawn)) + 4)) & 0x10) != 0 || (r.b(wrap16(e + kFlags)) & 0x20) == 0) continue;
        r.set_w(kBurstX, r.w(e));
        r.set_w(kBurstY, r.w(wrap16(e + kY)));
        r.set_b(wrap16(e + kMode), 0xff);
        r.set_w(wrap16(e + kFrame), kNone);
        burst_of_gems(s);
    }
    add_effect(s, data, r.w(pickup), r.w(wrap16(pickup + kY)), 0xe7, pickup);
}

// cs:87e6
Step take_extra_life(State& s, const ProgramData& data, std::uint16_t pickup) {
    play_sound(s, data, 4);
    if (gain_life(s) == Step::NotWritten) return Step::NotWritten;
    add_effect(s, data, s.player_x, s.player_y, kLifeEffect);
    clear_bonus_of(s.records, pickup);
    return Step::Done;
}

// cs:876c and cs:8790: the level's colours start down or up, through cs:6772.
void take_lights(State& s, const ProgramData& data, std::uint16_t pickup, bool out) {
    Records& r = s.records;
    if (r.b(core::place::kPaletteIsDark) != (out ? 1 : 0)) {
        if (out) play_sound(s, data, 1);
        r.set_b(core::place::kPaletteGoingDark, out ? 1 : 0);
        r.set_b(core::place::kPaletteGoingLight, out ? 0 : 1);
        r.set_b(core::place::kPaletteStep, 0);
        r.set_b(core::place::kPaletteIsDark, out ? 1 : 0);
    }
    clear_bonus_of(r, pickup);
}

// cs:87fd: a checkpoint, and the next one along lights up.
void take_checkpoint(State& s, std::uint16_t pickup) {
    Records& r = s.records;
    r.set_w(0x6bad, s.player_x);
    r.set_w(0x6baf, s.player_y);
    for (int i = 0; i < 0x46; ++i) {
        const auto frame = static_cast<std::uint16_t>(0x8f1d + i * 7 + 4);
        if (r.w(frame) == 0x118) r.set_w(frame, 0x119);
    }
    const std::uint16_t bonus = r.w(wrap16(pickup + 9));
    if (bonus != kNone) r.set_w(wrap16(bonus + 4), wrap16(r.w(wrap16(bonus + 4)) - 1));
}

// cs:854f: one of a set of letters. The second makes its mates visible.
void take_letter(State& s, const ProgramData& data, std::uint16_t pickup, std::uint16_t kind) {
    Records& r = s.records;
    play_sound(s, data, 8);
    const auto bit = static_cast<std::uint8_t>(kind - 0x2d);
    r.set_b(0x6ca8, static_cast<std::uint8_t>(r.b(0x6ca8) | (1u << bit)));
    if (bit == 1) {
        for (int i = 0; i < 0x46; ++i) {
            const auto frame = static_cast<std::uint16_t>(0x8f1d + i * 7 + 4);
            if (r.w(frame) == 0x116) r.set_w(frame, 0x117);
        }
    }
    clear_bonus_of(r, pickup);
}

// The kinds that the chain at cs:8442 tests one by one, before its ranges.
bool take_named_pickup(State& s, const ProgramData& data, std::uint16_t pickup, std::uint16_t kind, bool& ended) {
    Records& r = s.records;
    if (kind == 0x91) {  // cs:885f: stops the sparkles, and counts as a gem
        for (int i = 0; i < 0x14; ++i) r.set_b(static_cast<std::uint16_t>(0x6ea9 + i * 8 + 7), 7);
        play_sound(s, data, 8);
        take_counted(s, data, pickup, kind);
        return true;
    }
    if (kind == 0xe2 && as_signed(s.player_y) > 0x20) {  // cs:882a: a way out
        const int to = rules_of(data).secret_exit_to;
        if (to >= 0) r.set_b(core::place::kLevelNumber, static_cast<std::uint8_t>(to));
        r.set_b(core::place::kLevelExit, 1);
        ended = true;
        return true;
    }
    if (kind == 0x102) {  // cs:8859
        r.set_b(core::place::kLevelExit, 0xff);
        ended = true;
        return true;
    }
    if (kind == 0xe4) {
        take_checkpoint(s, pickup);
        ended = true;
        return true;
    }
    return false;
}

// cs:87ae
bool take_weapon(State& s, const ProgramData& data, std::uint16_t pickup, std::uint16_t kind) {
    const int weapon = kind == 0xd ? 0 : (kind == 0xb6 ? 1 : (kind == 0x2c ? 2 : (kind == 0xe0 ? 3 : -1)));
    if (weapon < 0) return false;
    play_sound(s, data, 8);
    s.weapon = static_cast<std::uint8_t>(weapon);
    clear_bonus_of(s.records, pickup);
    return true;
}

void take_flag_bit(State& s, const ProgramData& data, std::uint16_t pickup, std::uint16_t kind) {
    Records& r = s.records;
    play_sound(s, data, 8);
    const auto bit = static_cast<std::uint16_t>(kind - 0x27);
    if (kind < 0x27 || bit > 4) return;
    r.set_b(0x6ca7, static_cast<std::uint8_t>(r.b(0x6ca7) | (1u << bit)));
    clear_bonus_of(r, pickup);
}

void take_energy(State& s, const ProgramData& data, std::uint16_t pickup, bool& ended) {
    Records& r = s.records;
    if (r.b(kEnergy) >= 3) {
        ended = true;
        return;
    }
    r.set_b(kEnergy, static_cast<std::uint8_t>(r.b(kEnergy) + 1));
    play_sound(s, data, 4);
    clear_bonus_of(r, pickup);
}

}  // namespace

// cs:94f3: four gems in a fan.
void burst_of_gems(State& s) {
    std::uint16_t speed_x = 0x20;
    std::uint16_t speed_y = 0xff60;
    for (int i = 0; i < 4; ++i) {
        s.records.set_w(kBurstKind, random_gem(s.records));
        burst_pickups(s, 1, speed_x, speed_y);
        speed_x = wrap16(-speed_x);
        if (as_signed(speed_x) >= 0) {
            speed_x = wrap16(speed_x - 0x10);
            speed_y = wrap16(speed_y - 0x10);
        }
    }
}

// cs:850a. With one already, it stays where it is.
void take_glider(State& s, const ProgramData& data, std::uint16_t pickup) {
    play_sound(s, data, 8);
    if (s.has_glider != 0) return;
    s.has_glider = 1;
    s.move_anim = 0xff;
    clear_bonus_of(s.records, pickup);
}

Step take_pickup(State& s, const ProgramData& data, std::uint16_t pickup, std::uint16_t raw_kind, bool& ended) {
    ended = false;
    if (raw_kind == 0x1ca || raw_kind == 0x1cb) {
        take_hurting_shot(s, data);
        return Step::Done;
    }
    const auto kind = static_cast<std::uint16_t>(raw_kind - 0x35);
    if (kind == 0xae) return take_extra_life(s, data, pickup);
    if (take_named_pickup(s, data, pickup, kind, ended) || take_weapon(s, data, pickup, kind)) return Step::Done;
    if (kind <= 0x14) {
        take_small(s, data, pickup);
    } else if (kind <= 0x2c) {
        take_flag_bit(s, data, pickup, kind);
    } else if (kind <= 0x32) {
        take_letter(s, data, pickup, kind);
    } else if (kind <= 0x40) {
        take_bouncer(s, data, pickup, kind);
    } else if (kind <= 0x4a) {
        take_glider(s, data, pickup);
    } else if (kind <= 0xa6) {
        play_sound(s, data, 8);
        take_counted(s, data, pickup, kind);
    } else if (kind == 0xad) {
        take_energy(s, data, pickup, ended);
    } else if (kind == 0xa7 || kind == 0xa8) {
        take_trap(s, data, pickup);
    } else if (kind == 0xa9) {
        take_bomb(s, data, pickup);
    } else if (kind == 0xaa) {
        take_second_bomb(s, data, pickup);
    } else if (kind == 0xb5 || kind == 0xb4) {
        take_lights(s, data, pickup, kind == 0xb5);
    }
    return Step::Done;
}

bool is_scenery_pickup(std::uint16_t kind) { return kind == 0xe5 || kind == 0x12c || kind == 0x132 || kind == 0x134 || kind == 0x136; }


Step gain_life(State& s) {
    constexpr std::uint16_t kLives = 0x27d8;
    constexpr std::uint8_t kMostLives = 0x63;
    const std::uint8_t lives = s.records.b(kLives);
    if (lives > kMostLives) return not_written(s, 0x65e3);
    if (lives < kMostLives) s.records.set_b(kLives, static_cast<std::uint8_t>(lives + 1));
    return Step::Done;
}

std::uint8_t scatter_random(Records& r) {
    const std::uint16_t count = wrap16(r.w(0x2cef) + r.b(0x2cec));
    r.set_w(0x2cef, count);
    const auto a = static_cast<std::uint8_t>(r.b(0x2cec) + 3 + (count >> 8));
    r.set_b(0x2cec, a);
    const auto sum = static_cast<std::uint8_t>(r.b(0x2ced) + r.b(0x2cee));
    const auto b = static_cast<std::uint8_t>(sum + sum + a);
    r.set_b(0x2ced, b);
    r.set_b(0x2cee, static_cast<std::uint8_t>(r.b(0x2cee) ^ a ^ b));
    return b;
}

void add_effect(State& s, const ProgramData& data, std::uint16_t x, std::uint16_t y, std::uint16_t kind, std::uint16_t from_pickup) {
    Records& r = s.records;
    const std::uint16_t score_index = wrap16(kind - 0x4a);
    if (score_index <= 0x10) {
        const std::uint32_t total = (r.w(0x6c0e) | static_cast<std::uint32_t>(r.w(0x6c10)) << 16) + data.word(wrap16(0xa353 + score_index * 2));
        r.set_w(0x6c0e, static_cast<std::uint16_t>(total));
        r.set_w(0x6c10, static_cast<std::uint16_t>(total >> 16));
    }
    for (int i = 0; i < kEffectCount; ++i) {
        const auto e = static_cast<std::uint16_t>(kEffects + i * kStride);
        if (r.w(wrap16(e + kFrame)) != kNone) continue;
        r.set_w(wrap16(e + kFrame), kind);
        r.set_w(e, x);
        r.set_w(wrap16(e + kY), y);
        r.set_w(wrap16(e + kAnim), 0x2c);
        r.set_w(kLastEffect, e);
        if (from_pickup != 0) clear_bonus_of(r, from_pickup);
        return;
    }
}

void burst_pickups(State& s, int count, std::uint16_t speed_x, std::uint16_t speed_y) {
    Records& r = s.records;
    int placed = 0;
    for (std::uint16_t p = kPickups; p < 0x52e8; p = wrap16(p + kStride)) {
        if (r.w(wrap16(p + kFrame)) != kNone) continue;
        r.set_w(wrap16(p + kFrame), r.w(kBurstKind));
        r.set_b(wrap16(p + 0x11), 0);
        r.set_w(wrap16(p + kAnim), 0xc6);
        r.set_w(p, r.w(kBurstX));
        r.set_w(wrap16(p + kY), r.w(kBurstY));
        r.set_w(wrap16(p + 6), speed_x);
        r.set_w(wrap16(p + 0xe), speed_y);
        r.set_w(wrap16(p + 9), kNone);
        speed_x = wrap16(-speed_x);
        ++placed;
        if ((placed & 1) == 0) {
            if (placed > 0xc) speed_x = 0;
            speed_x = wrap16(speed_x - 0x10);
            speed_y = wrap16(speed_y - 0x10);
        }
        if (--count == 0) return;
    }
}

void switch_lights(State& s) {
    Records& r = s.records;
    const bool out = r.b(core::place::kPaletteIsDark) == 0;
    r.set_b(core::place::kPaletteGoingDark, out ? 1 : 0);
    r.set_b(core::place::kPaletteGoingLight, out ? 0 : 1);
    r.set_b(core::place::kPaletteStep, 0);
    r.set_b(core::place::kPaletteIsDark, out ? 1 : 0);
}

void spawn_cheat_pickup(State& s, std::uint16_t frame) {
    constexpr std::uint16_t kUp = 0xff90;
    constexpr std::uint16_t kAboveTheHead = 0x20;
    Records& r = s.records;
    r.set_w(kBurstKind, frame);
    r.set_w(kBurstX, s.player_x);
    r.set_w(kBurstY, wrap16(s.player_y - kAboveTheHead));
    burst_pickups(s, 1, 0, kUp);
}

}  // namespace systems
