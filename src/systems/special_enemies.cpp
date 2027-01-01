// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "systems/special_enemies.hpp"

#include "core/video.hpp"
#include "core/word.hpp"
#include "systems/boss.hpp"
#include "systems/contact_parts.hpp"
#include "systems/entities.hpp"
#include "systems/level_rules.hpp"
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

SpriteBox player_box(const State& s) { return {s.player_x, s.player_y, s.sprite_frame, true}; }
SpriteBox slot_box(const Records& r, std::uint16_t slot) { return {r.w(slot), r.w(wrap16(slot + kY)), r.w(wrap16(slot + kFrame)), false}; }

void knock_back(State& s, std::uint16_t speed_y, std::uint16_t speed_x) {
    s.move_override = 0x2c;
    s.attacking = 0;
    s.speed_y = speed_y;
    s.speed_x_shift = 3;
    s.speed_x = speed_x;
}

std::uint8_t saturating_dec(std::uint8_t v) { return v == 0 ? std::uint8_t{0} : static_cast<std::uint8_t>(v - 1); }
std::uint8_t next_of_three(std::uint8_t v) { return v >= 2 ? std::uint8_t{0} : static_cast<std::uint8_t>(v + 1); }

// Level 10's, cs:6add: it stays at the screen's corner, drawn into the back copy from cells at the map's top.
constexpr std::uint16_t kScriptAt = 0xa4f7, kScriptStart = 0xa4f9, kScriptHold = 0xa515, kBlowsToFlinch = 0xa516, kActing = 0xa517, kCastleHealth = 0xa519;
constexpr std::uint16_t kActFlinch = 0xa534, kActRoar = 0xa540, kCastleStartHealth = 0x18;
constexpr std::uint16_t kCastleHitX = 0xb9, kCastleHitY = 0x1e, kCastleHitSize = 0x32;
constexpr std::uint8_t kFireFlat = 0xff, kFireRain = 0xfe, kRoar = 0xfd, kCastleBeaten = 2;

// cs:6c0d: seven rows of six tiles, from their copies, by the latches.
void draw_castle_enemy(const State& s, MapView map, std::uint8_t picture) {
    if (s.video == nullptr) return;
    constexpr std::uint16_t kBackCopyPlace = 0x3f58, kTileCopiesAt = 0x5e80;
    constexpr int kRows = 7, kCols = 6, kTileRows = 16, kRowBytes = 0x28, kTileRowBytes = 2, kTileBytes = 0x20;
    auto cell = static_cast<std::uint16_t>(picture * kCols + 0x14);
    for (int row = 0; row < kRows; ++row) {
        for (int col = 0; col < kCols; ++col) {
            auto from = static_cast<std::uint16_t>(kTileCopiesAt + map.at(cell++) * kTileBytes);
            auto to = static_cast<std::uint16_t>(kBackCopyPlace + row * kTileRows * kRowBytes + col * kTileRowBytes);
            s.video->scene.tile_drawn(to, {true, true, map.at(static_cast<std::uint16_t>(cell - 1)), 0, 0, 0});
            for (int line = 0; line < kTileRows; ++line) {
                s.video->vram.copy_all_planes(to, from);
                s.video->vram.copy_all_planes(wrap16(to + 1), wrap16(from + 1));
                to = wrap16(to + kRowBytes);
                from = wrap16(from + kTileRowBytes);
            }
        }
        cell = wrap16(cell + 0x100 - kCols);
    }
}

// cs:6bdb
void castle_enemy_drops(State& s) {
    Records& r = s.records;
    r.set_w(kBurstX, kCastleHitX);
    r.set_w(kBurstY, kCastleHitY);
    std::uint16_t speed_x = 0x20;
    std::uint16_t speed_y = 0xff60;
    for (int i = 0; i < 4; ++i) {
        r.set_w(kBurstKind, 0x2137);
        burst_pickups(s, 1, speed_x, speed_y);
        speed_x = wrap16(-speed_x);
        if (as_signed(speed_x) >= 0) {
            speed_x = wrap16(speed_x - 0x10);
            speed_y = wrap16(speed_y - 0x10);
        }
    }
}

std::uint16_t free_pickup(const Records& r) {
    for (int i = 0; i < 0x20; ++i) {
        const auto p = static_cast<std::uint16_t>(kPickups + i * kStride);
        if (r.w(wrap16(p + kFrame)) == kNone) return p;
    }
    return 0;
}

void fire(State& s, std::uint16_t slot, std::uint16_t frame, std::uint16_t x, std::uint16_t y, std::uint16_t anim, std::uint16_t speed_x) {
    Records& r = s.records;
    r.set_w(wrap16(slot + kFrame), frame);
    r.set_w(slot, x);
    r.set_w(wrap16(slot + kY), y);
    r.set_b(wrap16(slot + 0x11), 0);
    r.set_w(wrap16(slot + kAnim), anim);
    r.set_w(wrap16(slot + 9), kNone);
    r.set_w(wrap16(slot + 6), speed_x);
    r.set_w(wrap16(slot + 0xe), 0);
}

// cs:6ca7: from its mouth, leftwards.
void fire_flat(State& s) {
    const std::uint16_t slot = free_pickup(s.records);
    if (slot != 0) fire(s, slot, 0x1ca, 0xc8, 0x58, 0x84, wrap16(-((scatter_random(s.records) & 0xf) << 3)));
}

// cs:6cf1: down from somewhere along the top.
void fire_rain(State& s) {
    const std::uint16_t slot = free_pickup(s.records);
    if (slot != 0) fire(s, slot, 0x1cb, wrap16((scatter_random(s.records) & 0x7f) - 0x10), 0, 0x42, 0);
}

void read_castle_script(Records& r, const ProgramData& data) {
    std::uint16_t at = r.w(kScriptAt);
    std::uint16_t act = data.word(at);
    if (act == 0xffff) {
        at = wrap16(at + data.word(wrap16(at + 2)));
        act = data.word(at);
    }
    r.set_w(kActing, act);
    r.set_b(kScriptHold, static_cast<std::uint8_t>(data.word(wrap16(at + 2))));
    r.set_w(kScriptAt, wrap16(at + 4));
}

// Only thrown weapons reach it, and they carry on through it.
void castle_enemy_hit(State& s) {
    Records& r = s.records;
    for (int i = 0; i < kThrownCount; ++i) {
        const auto slot = static_cast<std::uint16_t>(kThrownSlots + i * kStride);
        if (r.w(wrap16(slot + kFrame)) == kNone) continue;
        if (wrap16(r.w(slot) - kCastleHitX) >= kCastleHitSize || wrap16(r.w(wrap16(slot + kY)) - kCastleHitY) >= kCastleHitSize) continue;
        r.set_w(kActing, kActFlinch);
        r.set_b(kCastleHealth, saturating_dec(r.b(kCastleHealth)));
        if (r.b(kCastleHealth) == 0) castle_enemy_drops(s);
        const auto blows = static_cast<std::uint8_t>((r.b(kBlowsToFlinch) + 1) & 3);
        r.set_b(kBlowsToFlinch, blows);
        if (blows == 0) r.set_w(kActing, kActRoar);
        return;
    }
}

// cs:6b91: a script of pictures, with shots and jumps among them.
std::uint8_t next_castle_picture(State& s, const ProgramData& data) {
    Records& r = s.records;
    std::uint16_t at = r.w(kActing);
    for (;;) {
        const std::uint8_t step = data.byte(at);
        if (step == kFireFlat) {
            fire_flat(s);
            at = wrap16(at + 1);
        } else if (step == kFireRain) {
            fire_rain(s);
            at = wrap16(at + 1);
        } else if (step == kRoar) {
            play_sound(s, data, 2);
            at = wrap16(at + 1);
        } else if ((step & 0x80) != 0) {
            r.set_b(kScriptHold, saturating_dec(r.b(kScriptHold)));
            at = wrap16(at + core::signed_byte(step));
            r.set_w(kActing, at);
        } else {
            r.set_w(kActing, wrap16(r.w(kActing) + 1));
            return step;
        }
    }
}

void run_castle_enemy(State& s, const ProgramData& data, MapView map) {
    Records& r = s.records;
    if (r.w(kActing) == kNone) {
        r.set_w(kScriptAt, kScriptStart);
        r.set_w(kCastleHealth, kCastleStartHealth);
        r.set_b(kScriptHold, 0);
        r.set_b(kBlowsToFlinch, 3);
    }
    show_boss_bar(s, as_signed(r.w(kCastleHealth)) >> 2);
    if (r.w(kCastleHealth) == 0) {
        draw_castle_enemy(s, map, kCastleBeaten);
        return;
    }
    if (r.b(kScriptHold) == 0) read_castle_script(r, data);
    castle_enemy_hit(s);
    draw_castle_enemy(s, map, next_castle_picture(s, data));
}

// Level 6's, cs:6d34: five parts on poses, that stamp, with what the stamps bring down. Three of the parts in turn can be struck.
constexpr std::uint16_t kFlashing = 0xa324, kBlowsLeft = 0xa325, kPartsBeaten = 0xa326, kPartAPose = 0xa328, kUpperPose = 0xa329, kLowerPose = 0xa32a, kStampWait = 0xa32b, kRest = 0xa32c;
constexpr std::uint16_t kFalling = 0x7daf, kFallingBytes = 0xb, kFallingShown = 0x55ee, kParts = 0x5648, kPartBytes = 0x12;
constexpr std::uint16_t kUpperPoses = 0xa4b5, kLowerPoses = 0xa485, kPartAPoses = 0xa4e5;
constexpr std::uint16_t kPartA = 0x5648, kPartB = 0x565a, kPartC = 0x566c, kPartD = 0x567e, kPartE = 0x5690;
constexpr int kFallingCount = 5, kPartCount = 5;
constexpr std::uint16_t kFallsOutAt = 0x7d8, kStompBelow = 0x7bb, kPushedFrom = 0x3d8;
constexpr std::uint16_t kKnockUp = 0xff80, kKnockLeft = 0xff80;

void set_words(Records& r, const ProgramData& data, std::uint16_t table, std::uint16_t to) {
    r.set_w(to, data.word(table));
    r.set_w(wrap16(to + 2), data.word(wrap16(table + 2)));
    r.set_w(wrap16(to + 4), data.word(wrap16(table + 4)));
}

// cs:6d80: it falls, and sways. Its slot's frame picks up which way it sways.
void move_falling(Records& r, std::uint16_t rock, std::uint16_t shown, std::uint16_t frame) {
    r.set_w(wrap16(rock + 2), wrap16(r.w(wrap16(rock + 2)) + core::sar4(r.w(wrap16(rock + 6)))));
    const auto sway = wrap16(r.w(wrap16(rock + 8)) + core::signed_byte(r.b(wrap16(rock + 0xa))));
    r.set_w(wrap16(rock + 8), sway);
    if (as_signed(sway) >= 0x20 || as_signed(sway) < -0x20) r.set_b(wrap16(rock + 0xa), static_cast<std::uint8_t>(-r.b(wrap16(rock + 0xa))));
    const int across = as_signed(core::sar4(sway));
    if (across != 0) frame = wrap16(frame + (across > 0 ? 1 : 2));
    r.set_w(rock, wrap16(r.w(rock) + across));
    r.set_w(shown, r.w(rock));
    r.set_w(wrap16(shown + kY), r.w(wrap16(rock + 2)));
    if (as_signed(r.w(wrap16(rock + 2))) > kFallsOutAt) {
        r.set_w(wrap16(rock + kFrame), kNone);
        frame = kNone;
    }
    r.set_w(wrap16(shown + kFrame), frame);
}

void run_falling(State& s, const ProgramData& data) {
    Records& r = s.records;
    for (int i = 0; i < kFallingCount; ++i) {
        const auto rock = static_cast<std::uint16_t>(kFalling + i * kFallingBytes);
        const auto shown = static_cast<std::uint16_t>(kFallingShown + i * kPartBytes);
        const std::uint16_t frame = r.w(wrap16(rock + kFrame));
        if (frame == kNone) continue;
        if (s.dying == 0 && sprites_overlap(s, data, player_box(s), slot_box(r, shown))) {
            if (!s.cheat.passes_over()) {
                knock_back(s, kKnockUp, kKnockLeft);
                lose_energy_to_boss(s);
            }
            r.set_w(wrap16(rock + kFrame), kNone);
            r.set_w(wrap16(shown + kFrame), kNone);
            continue;
        }
        move_falling(r, rock, shown, frame);
    }
}

// cs:6dde: each part from its pose. What's been beaten stays gone.
void pose_parts(State& s, const ProgramData& data) {
    Records& r = s.records;
    r.set_w(wrap16(kPartC + kFrame), kNone);
    r.set_w(wrap16(kPartB + kFrame), kNone);
    if (r.w(kPartsBeaten) < 2) {
        const auto pose = static_cast<std::uint16_t>(kUpperPoses + 0xc * r.b(kUpperPose));
        set_words(r, data, pose, kPartC);
        set_words(r, data, wrap16(pose + 6), kPartB);
    }
    const auto lower = static_cast<std::uint16_t>(kLowerPoses + 0xc * r.b(kLowerPose));
    set_words(r, data, lower, kPartE);
    set_words(r, data, wrap16(lower + 6), kPartD);
    set_words(r, data, static_cast<std::uint16_t>(kPartAPoses + 6 * r.b(kPartAPose)), kPartA);
    if (r.w(kPartsBeaten) != 0) r.set_w(wrap16(kPartA + kFrame), kNone);
    if ((s.frame_count & 3) == 0) r.set_b(kPartAPose, next_of_three(r.b(kPartAPose)));
}

// cs:6ec7
void drop_falling(State& s) {
    Records& r = s.records;
    for (int i = 0; i < kFallingCount; ++i) {
        const auto rock = static_cast<std::uint16_t>(kFalling + i * kFallingBytes);
        if (r.w(wrap16(rock + kFrame)) != kNone) continue;
        r.set_w(wrap16(rock + kFrame), 0x1b3);
        r.set_w(wrap16(rock + 2), wrap16(s.player_y - 0x96));
        const std::uint8_t roll = scatter_random(r);
        const auto far = static_cast<std::uint8_t>(roll & 0x7c);
        r.set_w(rock, wrap16(s.player_x + core::signed_byte((far & 4) != 0 ? static_cast<std::uint8_t>(-far) : far)));
        r.set_w(wrap16(rock + 6), static_cast<std::uint16_t>(((roll & 3) + 1) << 4));
        r.set_w(wrap16(rock + 8), 0);
        r.set_b(wrap16(rock + 0xa), 4);
        return;
    }
}

// cs:6e8b: its stamp, which shakes the screen and shoves the player on the way down.
void stamp(State& s) {
    Records& r = s.records;
    r.set_b(kUpperPose, next_of_three(r.b(kUpperPose)));
    const std::uint8_t lower = next_of_three(r.b(kLowerPose));
    r.set_b(kLowerPose, lower);
    std::uint8_t wait = 1;
    if (lower != 1) {
        wait = 3;
        s.shake_left = 4;
        s.player_x = wrap16(s.player_x + 2);
        drop_falling(s);
    }
    r.set_b(kStampWait, wait);
    const auto rest = static_cast<std::uint8_t>(r.b(kRest) - 1);
    r.set_b(kRest, rest);
    if (rest != 0) return;
    r.set_b(kRest, static_cast<std::uint8_t>((scatter_random(r) & 0xf) << 3));
    r.set_b(kStampWait, static_cast<std::uint8_t>(((scatter_random(r) & 0xf) << 3) + 0x40));
    r.set_b(kUpperPose, 0);
}

// cs:6f46: its lower parts hurt only down near the floor, and throw the player up all the same. True if they touched.
bool lower_parts_on_player(State& s, const ProgramData& data) {
    Records& r = s.records;
    if (!sprites_overlap(s, data, player_box(s), slot_box(r, kPartE)) && !sprites_overlap(s, data, player_box(s), slot_box(r, kPartD))) return false;
    const bool low = as_signed(s.player_y) > kStompBelow;
    if (low && s.cheat.passes_over()) return true;
    s.speed_y = 0xff60;
    if (low) {
        knock_back(s, 0xff60, kKnockLeft);
        lose_energy_to_boss(s);
        lose_energy_to_boss(s);
        lose_energy_to_boss(s);
    }
    return true;
}

// cs:6f99: one to bounce on.
void bounce_on_part(State& s, const ProgramData& data) {
    if (!sprites_overlap(s, data, player_box(s), slot_box(s.records, kPartE)) || s.overlap_seen == 0) return;
    s.speed_y = s.input_up != 0 ? 0xff80 : 0xffc0;
}

// cs:703d: all three beaten: gems, one more pickup, and nothing left of it.
void tree_enemy_beaten(State& s) {
    Records& r = s.records;
    r.set_w(kBurstX, wrap16(r.w(kParts) - 0xc8));
    r.set_w(kBurstY, r.w(wrap16(kParts + 2)));
    burst_of_gems(s);
    r.set_w(kBurstX, wrap16(r.w(kBurstX) + 0x20));
    r.set_w(kBurstY, wrap16(r.w(kBurstY) + 0x20));
    burst_of_gems(s);
    r.set_w(kBurstX, wrap16(r.w(kBurstX) - 0x40));
    burst_of_gems(s);
    r.set_w(kBurstX, wrap16(r.w(kBurstX) - 0x20));
    r.set_w(kBurstY, wrap16(r.w(kBurstY) - 0x40));
    burst_of_gems(s);
    r.set_w(kBurstKind, 0x63);
    burst_pickups(s, 1, 0, 0);
    for (int i = 0; i < kPartCount; ++i) {
        r.set_w(static_cast<std::uint16_t>(kFallingShown + i * kPartBytes + kFrame), kNone);
        r.set_w(static_cast<std::uint16_t>(kParts + i * kPartBytes + kFrame), kNone);
    }
}

// cs:7001
void part_struck(State& s, std::uint16_t part, std::uint16_t hitter) {
    Records& r = s.records;
    const auto flags = wrap16(part + kFlags);
    r.set_b(flags, r.b(flags) ^ 0x40);
    if (r.w(kPartsBeaten) != 0) r.set_b(wrap16(flags - kPartBytes), r.b(wrap16(flags - kPartBytes)) ^ 0x40);
    take_hitter(s, hitter);
    r.set_b(kFlashing, 6);
    if (r.w(kPartsBeaten) < 2) {
        r.set_b(kUpperPose, 3);
        r.set_b(kLowerPose, 3);
    }
    const auto left = static_cast<std::uint8_t>(r.b(kBlowsLeft) - 1);
    r.set_b(kBlowsLeft, left);
    if (left != 0) return;
    r.set_b(kBlowsLeft, 7);
    r.set_w(kPartsBeaten, wrap16(r.w(kPartsBeaten) + 1));
    if (r.w(kPartsBeaten) == 3) tree_enemy_beaten(s);
}

// cs:6fbb: the weapon, or a thrown one, at the part whose turn it is.
void weapon_on_part(State& s, const ProgramData& data) {
    const auto part = static_cast<std::uint16_t>(kPartA + 0x24 * s.records.b(kPartsBeaten));
    const auto touches = [&](std::uint16_t hitter) {
        if (hitter_frame(s, hitter) == kNone) return false;
        s.overlap_for_weapon = 1;
        const bool hit = sprites_overlap(s, data, slot_box(s.records, part), hitter_box(s, hitter));
        s.overlap_for_weapon = 0;
        return hit;
    };
    if (touches(kWeaponSlot)) {
        part_struck(s, part, kWeaponSlot);
        return;
    }
    for (int i = 0; i < kThrownCount; ++i) {
        const auto slot = static_cast<std::uint16_t>(kThrownSlots + i * kStride);
        if (touches(slot)) {
            part_struck(s, part, slot);
            return;
        }
    }
}

void against_tree_enemy(State& s, const ProgramData& data, bool may_stamp_player) {
    if (s.dying != 0) return;
    if (!may_stamp_player || !lower_parts_on_player(s, data)) bounce_on_part(s, data);
    weapon_on_part(s, data);
    if (as_signed(s.player_x) > kPushedFrom) {
        knock_back(s, 0xff70, 0xff60);
        if (s.cheat.god != core::God::Untouchable) lose_energy_to_boss(s);  // it still can't be walked past
    }
}

void run_tree_enemy(State& s, const ProgramData& data) {
    Records& r = s.records;
    show_boss_bar(s, (2 - as_signed(r.w(kPartsBeaten))) * 2);
    run_falling(s, data);
    pose_parts(s, data);
    const std::uint8_t flashing = r.b(kFlashing);
    bool stamped = false;
    if (flashing >= 1) {
        if (flashing == 1) {
            r.set_b(kUpperPose, 2);
            r.set_b(kLowerPose, static_cast<std::uint8_t>(r.b(kLowerPose) - 1));
            r.set_b(kStampWait, static_cast<std::uint8_t>(r.b(kStampWait) + 5));
        }
        r.set_b(kFlashing, static_cast<std::uint8_t>(flashing - 1));
    } else if (r.b(kStampWait) == 0) {
        stamp(s);
        stamped = true;
    }
    against_tree_enemy(s, data, stamped);
    r.set_b(kStampWait, saturating_dec(r.b(kStampWait)));
}

}  // namespace

void run_special_enemy(State& s, const ProgramData& data, MapView map) {
    const LevelRules& rules = rules_of(data);
    if (rules.has_tree_enemy && (s.camera_lock_flags & 0xfe) == 0 && s.records.w(kPartsBeaten) != 3) run_tree_enemy(s, data);
    if (rules.has_castle_enemy) run_castle_enemy(s, data, map);
}

void start_tree_fight(State& s) {
    Records& r = s.records;
    s.camera_lock_flags &= 1;
    r.set_b(kFlashing, 0);
    r.set_b(kBlowsLeft, 5);
    r.set_b(kPartsBeaten, 0);
    r.set_b(kPartAPose, 0);
    r.set_b(kLowerPose, 1);
    r.set_b(kUpperPose, 0);
    r.set_b(kStampWait, 0x6e);
    r.set_b(kRest, 8);
    for (std::uint16_t i = 0; i < 0x69; ++i) r.set_b(static_cast<std::uint16_t>(0x5570 + i), 0xff);
}

}  // namespace systems
