// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "systems/boss.hpp"

#include "core/places.hpp"
#include "core/word.hpp"
#include "systems/contact_parts.hpp"
#include "systems/entities.hpp"
#include "systems/life_lost.hpp"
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

// What the level gives it, which a lost life brings back.
constexpr std::uint16_t kXLow = 0x91f7, kXHigh = 0x91f9, kToughness = 0x91fb, kHealth = 0x91fc, kBossX = 0x91ff, kBossY = 0x9201;
// What only lasts a life.
constexpr std::uint16_t kTemper = 0x6c05, kBossSpeedX = 0x6c06, kBossSpeedY = 0x6c08, kStartedAnim = 0x6c0a;
constexpr std::uint16_t kTimer = 0xa3f7, kPoseFlags = 0xa3f9, kFacesRight = 0xa3fa, kApart = 0xa3fb, kLastBlow = 0xa3fd, kAnimPlace = 0xa3ff, kAnim = 0xa401;
// The parts' places as they're worked out, each x, y and frame. The first is the boss's own, with the frame of its pose's first part.
constexpr std::uint16_t kRoot = 0xa403, kBody = 0xa409, kThird = 0xa40f, kFourth = 0xa415, kFifth = 0xa41b;
// Which slot holds which part, as the pose says.
constexpr std::uint16_t kFifthSlot = 0xa421, kFourthSlot = 0xa423, kThirdSlot = 0xa425;
constexpr std::uint16_t kPoses = 0xa571, kPoseBytes = 0x14, kPartOffsets = 0xa6ed, kFloorKinds = 0x7f5e;
constexpr std::uint16_t kPartSlots = 0x5648, kBarSlots = 0x56a2, kBarFrame = 0x135, kBarX = 0xd, kBarGap = 5, kBarY = 0xaa;
constexpr int kPartCount = 5, kBarPieces = 8;
constexpr std::uint8_t kMusic = 0xd, kDying = 6;
constexpr std::uint16_t kShieldLow = 0x19c, kShieldHigh = 0x19d;
constexpr std::uint8_t kFlash = 0x40, kPoseDips = 0x40;
constexpr std::uint16_t kVisible = 0x2000;

// Animations, by where they lie.
constexpr std::uint16_t kAnimWaits = 0xa427, kAnimStands = 0xa434, kAnimWalks = 0xa43b, kAnimRises = 0xa45e, kAnimFalls = 0xa460, kAnimFallsHurt = 0xa462, kAnimDrops = 0xa464;
constexpr std::uint16_t kAnimSquares = 0xa46b, kAnimJabs = 0xa470, kAnimStrikes = 0xa475, kAnimReels = 0xa47e, kAnimDies = 0xa480;

std::uint16_t abs16(int v) { return wrap16(as_signed(wrap16(v)) < 0 ? -v : v); }

struct Boss {
    Boss(State& state, const ProgramData& tables, MapView level_map) : s(state), data(tables), map(level_map) {}

    State& s;
    const ProgramData& data;
    MapView map;

    Records& r() const { return s.records; }
    std::uint8_t kind() const { return r().b(kBossKind); }
    std::uint16_t x() const { return r().w(kBossX); }
    std::uint16_t y() const { return r().w(kBossY); }
    std::uint16_t health() const { return r().w(kHealth); }
    std::uint16_t apart() const { return r().w(kApart); }
    std::uint16_t timer() const { return r().w(kTimer); }
    std::uint16_t speed_y() const { return r().w(kBossSpeedY); }
    std::uint8_t temper() const { return r().b(kTemper); }
    void set_anim(std::uint16_t a) const { r().set_w(kAnim, a); }
    void set_speed_x(std::uint16_t v) const { r().set_w(kBossSpeedX, v); }
    void set_speed_y(std::uint16_t v) const { r().set_w(kBossSpeedY, v); }
    std::uint16_t tick() const {
        r().set_w(kTimer, wrap16(timer() + 1));
        return timer();
    }
    void become(std::uint8_t kind) const {
        r().set_b(kBossKind, kind);
        r().set_w(kTimer, 0);
    }
    bool player_is_right_of_it() const { return as_signed(s.player_x) > as_signed(x()); }
    void anger() const { r().set_b(kTemper, core::saturating_inc(temper())); }  // cs:757a
};

int bar_pieces(const Boss& b) {
    const std::uint16_t first = b.r().w(wrap16(kPartSlots + kFrame));
    if (first == kNone || b.kind() == kDying || (first & kVisible) == 0) return 0;
    return b.health() >> 3;
}

// Falls until a floor tile stops it, and a landing with speed shakes the screen.
void land_or_fall(const Boss& b) {
    Records& r = b.r();
    const int speed = as_signed(b.speed_y());
    if (speed >= 0) {
        const auto row = static_cast<std::uint16_t>((core::sar4(b.y()) & 0xff) << 8);
        const auto col = static_cast<std::uint16_t>(core::sar4(b.x()) & 0xff);
        if (b.data.byte(wrap16(kFloorKinds + b.map.at(row | col))) != 0) {
            r.set_b(kBossY, r.b(kBossY) & 0xf0);
            if (speed != 0) b.s.shake_left = 7;
            b.set_speed_y(0);
            b.set_speed_x(0);
            return;
        }
    }
    if (speed < 0xe0) b.set_speed_y(wrap16(speed + 0x10));
}

void move(const Boss& b) {
    Records& r = b.r();
    const int moved = as_signed(wrap16(core::sar4(r.w(kBossSpeedX)) + b.x()));
    if (moved >= 0 && as_signed(r.w(kXLow)) <= moved && as_signed(r.w(kXHigh)) >= moved) r.set_w(kBossX, wrap16(moved));
    r.set_w(kBossY, wrap16(b.y() + core::sar4(b.speed_y())));
    land_or_fall(b);
}

SpriteBox box_of_slot(const Records& r, std::uint16_t slot) { return {r.w(slot), r.w(wrap16(slot + kY)), r.w(wrap16(slot + kFrame)), false}; }
SpriteBox box_of_player(const State& s) { return {s.player_x, s.player_y, s.sprite_frame, true}; }

// cs:81f3
void part_hits_player(const Boss& b, std::uint16_t part) {
    Records& r = b.r();
    State& s = b.s;
    const std::uint16_t frame = r.w(wrap16(part + kFrame));
    if (frame == kNone || (frame & kVisible) == 0) return;
    if (!sprites_overlap(s, b.data, box_of_player(s), box_of_slot(r, part))) return;
    if (s.cheat.passes_over()) return;
    const auto temper = static_cast<std::uint8_t>(b.temper() - (4 - r.b(kToughness)));
    r.set_b(kTemper, (temper & 0x80) != 0 ? 0 : temper);
    lose_energy_to_boss(s);
    play_sound(s, b.data, 1);
    s.move_override = 0x2c;
    s.attacking = 0;
    s.speed_y = 0xff80;
    s.speed_x_shift = 3;
    s.speed_x = as_signed(s.player_x) >= as_signed(b.x()) ? 0x80 : 0xff80;
    s.gliding = 0;
}

// cs:81b4: two parts hurt, and the third is one to bounce on.
void against_player(const Boss& b) {
    State& s = b.s;
    Records& r = b.r();
    if (s.dying != 0) return;
    part_hits_player(b, r.w(kFifthSlot));
    part_hits_player(b, r.w(kFourthSlot));
    if (!sprites_overlap(s, b.data, box_of_player(s), box_of_slot(r, r.w(kThirdSlot))) || s.overlap_seen == 0) return;
    if (s.input_up == 0) {
        s.speed_y = 0xffc0;
        return;
    }
    play_sound(s, b.data, 3);
    s.speed_y = 0xff80;
}

void waiting(const Boss& b) {
    if (b.apart() >= 0xfa) {
        b.r().set_b(kTemper, 0);
        b.set_anim(kAnimWaits);
        return;
    }
    b.become(1);
}

void standing(const Boss& b) {
    if (b.apart() >= 0xfa) {
        b.r().set_b(kBossKind, 0);
        return;
    }
    const std::uint16_t time = b.tick();
    if (b.health() < 0x3c) {
        b.r().set_b(kBossKind, 2);
        return;
    }
    b.set_anim(kAnimStands);
    if (time >= 0x6e) {
        b.become(2);
        b.anger();
    } else if (b.s.attacking != 0 && (b.s.frame_count & 7) == 0) {
        b.anger();
    } else if (b.temper() >= 0xa) {
        b.become(3);
    } else if (b.temper() > 3) {
        b.become(2);
    }
}

// cs:72ff: a leap to land by the player, or as far as its toughness allows.
void leap_at_player(const Boss& b) {
    const std::uint16_t reach = wrap16(b.r().b(kToughness) * 0x50);
    const int from_player = as_signed(wrap16(b.x() - b.s.player_x));
    const std::uint16_t away = abs16(from_player);
    b.set_anim(kAnimRises);
    std::uint16_t up = 0xffa0;
    std::uint16_t across = 0x30;
    if (away <= reach) {
        const auto strength = static_cast<std::uint16_t>((away / 0xe & 0xff) << 4);
        across = strength >> 1;
        up = wrap16(-strength);
    }
    b.set_speed_y(up);
    b.set_speed_x(from_player < 0 ? across : wrap16(-across));
}

void leaping(const Boss& b, std::uint16_t time) {
    if (as_signed(b.speed_y()) > 0) b.set_anim(as_signed(b.health()) >= 0x64 ? kAnimFalls : kAnimFallsHurt);
    if (b.apart() <= 0x50) {
        b.become(3);
        b.r().set_b(kTemper, 0xb);
    } else if (time == 0x58) {
        leap_at_player(b);
    } else if (time > 0x58 && b.speed_y() == 0) {
        b.r().set_b(kTemper, 3);
        b.become(1);
    }
}

void walking(const Boss& b) {
    const std::uint16_t time = b.tick();
    if (time > 0x2c) {
        leaping(b, time);
        return;
    }
    against_player(b);
    if (time == 0x2c) {
        b.set_speed_y(0xff20);
        if (b.health() < 0x28 && b.apart() < 0x50) b.become(4);
        b.set_anim(kAnimRises);
    } else if (b.apart() < 0x4b) {
        b.become(3);
    } else {
        b.set_anim(kAnimWalks);
    }
}

void close_in(const Boss& b) {
    b.set_speed_y(0xffaf);
    b.set_speed_x(b.player_is_right_of_it() ? 0x50 : 0xffb0);
}

void fighting(const Boss& b) {
    against_player(b);
    const std::uint16_t time = b.tick();
    const std::uint16_t lasts = abs16(b.health() - 0x32) <= 0x19 ? 0x9a : 0x42;
    if (time > lasts) {
        b.become(2);
    } else if (as_signed(b.speed_y()) != 0) {
        b.set_anim(as_signed(b.speed_y()) < 0 ? kAnimRises : kAnimDrops);
    } else if (b.apart() >= 0x64) {
        close_in(b);
    } else if (b.apart() <= 0x19) {
        b.set_anim(kAnimJabs);
    } else if (b.apart() <= 0x23) {
        b.become(4);
    } else {
        if (b.temper() == 0) b.become(7);
        b.set_anim(kAnimSquares);
    }
}

void striking(const Boss& b) {
    against_player(b);
    if (b.tick() > 0x42) {
        b.become(3);
        return;
    }
    b.set_anim(kAnimStrikes);
    if (b.speed_y() == 0) b.s.shake_left = 4;
}

void reeling(const Boss& b) {
    if (b.tick() > 0x13) {
        b.become(1);
        return;
    }
    b.set_anim(kAnimReels);
}

// cs:7491: it's gone, in a shower of gems around where it was, and what it leaves.
void die(const Boss& b) {
    Records& r = b.r();
    r.set_b(kBossKind, kNoBoss);
    for (int i = 0; i < kPartCount; ++i) r.set_w(static_cast<std::uint16_t>(kPartSlots + i * kStride + kFrame), kNone);
    r.set_w(kBurstX, r.w(kPartSlots));
    r.set_w(kBurstY, r.w(wrap16(kPartSlots + kY)));
    burst_of_gems(b.s);
    r.set_w(kBurstX, wrap16(r.w(kBurstX) + 0x20));
    r.set_w(kBurstY, wrap16(r.w(kBurstY) + 0x20));
    burst_of_gems(b.s);
    r.set_w(kBurstX, wrap16(r.w(kBurstX) - 0x40));
    burst_of_gems(b.s);
    r.set_w(kBurstX, wrap16(r.w(kBurstX) - 0x20));
    r.set_w(kBurstY, wrap16(r.w(kBurstY) - 0x40));
    burst_of_gems(b.s);
    r.set_w(kBurstKind, 0x63);
    burst_pickups(b.s, 1, 0, 0);
}

void pouncing(const Boss& b) {
    if (b.tick() > 0x2c) {
        b.r().set_b(kBossKind, 1);
        return;
    }
    b.set_anim(kAnimRises);
    const int speed = as_signed(b.speed_y());
    if (speed > 0) {
        b.set_anim(kAnimFalls);
    } else if (speed == 0) {
        b.set_speed_y(0xff9f);
        b.set_speed_x(b.player_is_right_of_it() ? 0xffd0 : 0x30);
    }
}

// cs:94dc: how far one frame of a part sits from another, as x in the low byte and y in the high.
std::uint16_t part_offset(const ProgramData& data, std::uint16_t from, std::uint16_t to) {
    std::uint16_t at = kPartOffsets;
    while (data.word(at) != from || data.word(wrap16(at + 2)) != to) at = wrap16(at + 6);
    return data.word(wrap16(at + 4));
}

// One part's place, from the place it hangs on.
void place_part(const Boss& b, std::uint16_t part, std::uint16_t on, std::uint16_t from_frame, std::uint16_t frame) {
    Records& r = b.r();
    const std::uint16_t offset = part_offset(b.data, from_frame, frame);
    const int across = core::signed_byte(static_cast<std::uint8_t>(offset));
    r.set_w(part, wrap16((r.b(kFacesRight) != 0 ? -across : across) + r.w(on)));
    r.set_w(wrap16(part + kY), wrap16(core::signed_byte(static_cast<std::uint8_t>(offset >> 8)) + r.w(wrap16(on + kY))));
    r.set_w(wrap16(part + kFrame), frame);
}

// cs:93b2 and cs:93f6: a pose's parts, into their slots.
void show_pose(const Boss& b, std::uint16_t pose) {
    Records& r = b.r();
    r.set_w(wrap16(kRoot + kFrame), b.data.word(pose));
    const std::uint16_t body = b.data.word(wrap16(pose + 2));
    place_part(b, kBody, kRoot, b.data.word(pose), body);
    place_part(b, kThird, kBody, body, b.data.word(wrap16(pose + 4)));
    place_part(b, kFourth, kBody, body, b.data.word(wrap16(pose + 6)));
    place_part(b, kFifth, kBody, body, b.data.word(wrap16(pose + 8)));
    if ((r.b(kPoseFlags) & kPoseDips) != 0) {
        r.set_w(wrap16(kBody + kY), wrap16(r.w(wrap16(kBody + kY)) + 2));
        for (const std::uint16_t part : {kThird, kFifth, kFourth}) r.set_w(wrap16(part + kY), wrap16(r.w(wrap16(part + kY)) + 1));
    }
    if (r.b(kFacesRight) != 0) {
        for (const std::uint16_t part : {kRoot, kBody, kThird, kFourth, kFifth}) {
            const auto top = wrap16(part + kFrame + 1);
            r.set_b(top, r.b(top) ^ 0x80);
        }
    }
    for (int i = 0; i < kPartCount; ++i) {
        const auto slot = static_cast<std::uint16_t>(kPartSlots + i * kStride);
        const std::uint16_t part = b.data.word(static_cast<std::uint16_t>(pose + 0xa + i * 2));
        if (part == kFourth) r.set_w(kFourthSlot, slot);
        if (part == kFifth) r.set_w(kFifthSlot, slot);
        if (part == kThird) r.set_w(kThirdSlot, slot);
        r.set_w(slot, r.w(part));
        r.set_w(wrap16(slot + kY), r.w(wrap16(part + kY)));
        r.set_w(wrap16(slot + kFrame), r.w(wrap16(part + kFrame)));
    }
}

// cs:7534: the animation's next pose. A byte with the top bit set jumps back by itself.
std::uint16_t next_pose(const Boss& b) {
    Records& r = b.r();
    const std::uint16_t anim = r.w(kAnim);
    if (r.w(kStartedAnim) != anim) {
        r.set_w(kStartedAnim, anim);
        r.set_w(kAnimPlace, anim);
    }
    std::uint8_t entry = b.data.byte(r.w(kAnimPlace));
    while ((entry & 0x80) != 0) {
        r.set_w(kAnimPlace, wrap16(r.w(kAnimPlace) + core::signed_byte(entry)));
        entry = b.data.byte(r.w(kAnimPlace));
    }
    r.set_b(kPoseFlags, entry);
    r.set_w(kAnimPlace, wrap16(r.w(kAnimPlace) + 1));
    return wrap16(kPoses + (entry & 0xbf) * kPoseBytes);
}

bool struck_by(const Boss& b, std::uint16_t hitter) {
    State& s = b.s;
    Records& r = b.r();
    if (hitter_frame(s, hitter) == kNone) return false;
    const std::uint16_t shield = r.w(kFourthSlot);
    const auto frame = static_cast<std::uint16_t>(r.w(wrap16(shield + kFrame)) & 0x1fff);
    if ((frame == kShieldLow || frame == kShieldHigh) && sprites_overlap(s, b.data, hitter_box(s, hitter), box_of_slot(r, shield))) {
        take_hitter(s, hitter);
        return false;
    }
    return sprites_overlap(s, b.data, hitter_box(s, hitter), box_of_slot(r, r.w(kThirdSlot)));
}

// cs:80f7. Nothing lands within 0x16 frames of the last blow.
void take_blow(const Boss& b, std::uint16_t hitter) {
    State& s = b.s;
    Records& r = b.r();
    if (abs16(s.frame_count - r.w(kLastBlow)) <= 0x16) return;
    r.set_w(kLastBlow, s.frame_count);
    play_sound(s, b.data, 8);
    for (int i = 0; i < kPartCount; ++i) {
        const auto top = static_cast<std::uint16_t>(kPartSlots + i * kStride + kFlags);
        r.set_b(top, r.b(top) | kFlash);
    }
    s.has_glider = 0;
    b.anger();
    const std::uint8_t strength = s.weapon_reach;
    r.set_w(kHealth, wrap16(b.health() - strength));
    if (as_signed(b.health()) < 0) {
        r.set_b(kBossKind, kDying);
        b.set_speed_y(0xff80);
        return;
    }
    if (strength > 0x14) {
        b.set_speed_x(as_signed(b.x()) >= as_signed(s.player_x) ? 0x30 : 0xffd0);
        b.set_speed_y(as_signed(b.speed_y()) > 0 ? 0xff80 : 0xffc0);
        r.set_b(kBossKind, 5);
    }
    r.set_w(kTimer, 0);
    take_hitter(s, hitter);
}

// cs:80de
void check_blows(const Boss& b) {
    if (struck_by(b, kWeaponSlot)) {
        take_blow(b, kWeaponSlot);
        return;
    }
    for (int i = 0; i < kThrownCount; ++i) {
        const auto slot = static_cast<std::uint16_t>(kThrownSlots + i * kStride);
        if (struck_by(b, slot)) {
            take_blow(b, slot);
            return;
        }
    }
}

// cs:71ab: what its state does. True if it goes on to show a pose, as all but its death do.
bool act(const Boss& b) {
    switch (b.kind()) {
        case 0: waiting(b); break;
        case 1: standing(b); break;
        case 2: walking(b); break;
        case 3: fighting(b); break;
        case 4: striking(b); break;
        case 5: reeling(b); break;
        case kDying:
            b.set_anim(kAnimDies);
            if (as_signed(b.speed_y()) >= 0) {
                die(b);
                return false;
            }
            break;
        case 7: pouncing(b); break;
        default: break;
    }
    return true;
}

}  // namespace

void show_boss_bar(State& s, int pieces) {
    if (pieces > kBarPieces) pieces = kBarPieces;
    if (pieces != 0 && s.music_wanted) s.music_wanted(kMusic);
    for (int i = 0; i < kBarPieces; ++i) {
        const auto slot = static_cast<std::uint16_t>(kBarSlots + i * kStride);
        if (i >= pieces) {
            s.records.set_w(wrap16(slot + kFrame), kNone);
            continue;
        }
        s.records.set_w(wrap16(slot + kFrame), kBarFrame);
        s.records.set_w(slot, static_cast<std::uint16_t>(kBarX + i * kBarGap));
        s.records.set_w(wrap16(slot + kY), kBarY);
    }
}

void lose_energy_to_boss(State& s) {
    Records& r = s.records;
    if (!s.cheat.spares()) {
        const auto count = static_cast<std::uint8_t>(r.b(0x6bc9) - 1);
        r.set_b(0x6bc9, count);
        if ((count & 0x80) != 0) {
            r.set_b(0x6bc9, 5);
            const auto energy = static_cast<std::uint8_t>(r.b(kEnergy) - 1);
            r.set_b(kEnergy, energy);
            if ((energy & 0x80) != 0) lose_life(s);
        }
    }
    r.set_w(kBurstX, s.player_x);
    r.set_w(kBurstY, wrap16(s.player_y - 0x30));
    r.set_w(kBurstKind, 0x2046);
    burst_pickups(s, 1, (r.b(0x6bc9) & 1) != 0 ? 0xffd0 : 0x30, 0xff80);
}

void run_boss(State& s, const ProgramData& data, MapView map) {
    const Boss b{s, data, map};
    Records& r = s.records;
    show_boss_bar(b.s, bar_pieces(b));
    move(b);
    r.set_b(kFacesRight, b.x() < s.player_x ? 1 : 0);
    r.set_w(kApart, abs16(s.player_x - b.x()));
    if (b.apart() > 0x190 || abs16(s.player_y - b.y()) > 0xfa) return;
    if (!act(b)) return;
    const std::uint16_t pose = next_pose(b);
    r.set_w(kRoot, b.x());
    r.set_w(wrap16(kRoot + kY), b.y());
    show_pose(b, pose);
    check_blows(b);
}

void beat_boss(State& s) {
    if (s.records.b(kBossKind) == kNoBoss) return;
    s.records.set_b(kBossKind, kDying);
    s.records.set_w(kBossSpeedY, 0xff80);
}

}  // namespace systems
