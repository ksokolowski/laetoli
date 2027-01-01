// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "core/word.hpp"
#include "core/places.hpp"
#include "systems/boss.hpp"
#include "systems/enemy.hpp"
#include "systems/level_rules.hpp"
#include "systems/special_enemies.hpp"

namespace systems {
namespace {

using core::as_signed;
using core::MapView;
using core::ProgramData;
using core::Records;
using core::State;
using core::wrap16;
using namespace entity;

constexpr int kTilePixels = 16;  // a map tile's side

// cs:8048 and cs:8058: the animation back to before its last marker, or on past the next.
void anim_back(const Enemy& e) {
    std::uint16_t a = e.r().w(wrap16(e.at + kAnim));
    do {
        a = wrap16(a - 2);
    } while (as_signed(e.data.word(a)) >= 0);
    e.r().set_w(wrap16(e.at + kAnim), a);
}
void anim_forward(const Enemy& e) {
    std::uint16_t a = e.r().w(wrap16(e.at + kAnim));
    while (as_signed(e.data.word(a)) >= 0) a = wrap16(a + 2);
    e.r().set_w(wrap16(e.at + kAnim), wrap16(a + 2));
}

// cs:6a7d
int slope_at(const Enemy& e, std::uint8_t tile) {
    const std::uint8_t height = e.data.byte(wrap16(kSlopeAt + tile));
    if ((height & 0x30) == 0) return byte_signed(height);
    const auto across = static_cast<std::uint8_t>((e.x() & 0xf) / 3);
    const auto base = static_cast<std::uint8_t>(height & 0xf);
    return byte_signed(static_cast<std::uint8_t>((height & 0x10) != 0 ? base + across : base - across));
}

// cs:6a21: on the floor, or falling.
void settle_on_floor(const Enemy& e, std::uint8_t under, std::uint8_t above) {
    e.set_y(wrap16(e.y() - 0x10));
    std::uint8_t floor = above;
    if (e.data.byte(wrap16(kShapeAt + floor)) == 0) {
        e.set_y(wrap16(e.y() + 0x10));
        floor = under;
        if (e.data.byte(wrap16(kShapeAt + floor)) == 0) {
            if (as_signed(e.vy()) < 0x100) e.set_vy(wrap16(e.vy() + 0x10));
            return;
        }
    }
    const int rise = slope_at(e, floor);
    e.set_y(wrap16((e.y() & 0xfff0) + rise));
    std::uint16_t bounce = 0;
    if ((e.sb(kRecordState) & 0x20) == 0) {
        const int half = as_signed(wrap16(-e.vy())) >> 1;
        if ((half < 0 ? -half : half) > 0x20) bounce = wrap16(half);
    }
    e.set_vy(bounce);
}

// cs:698c: walls and floors, for those that care.
void collide_enemy(const Enemy& e) {
    const auto col = static_cast<std::uint8_t>(core::sar4(e.x()));
    const auto row = static_cast<std::uint8_t>(core::sar4(e.y()));
    const auto at = static_cast<std::uint16_t>(row << 8 | col);
    const std::uint8_t under = e.map.at(at);
    const std::uint8_t above = e.map.at(wrap16(at - 0x100));
    const int vx = as_signed(e.vx());
    const int ahead = vx == 0 ? 0 : (vx > 0 ? 1 : -1);
    const std::uint8_t wall = e.data.byte(wrap16(kWallAt + e.map.at(wrap16(at + ahead - 0x100))));
    const std::uint8_t state = e.sb(kRecordState);
    if ((state & 0x40) != 0 && (state & 0x80) != 0) {
        if (wall != 0) {
            e.set_x(wrap16(e.x() - core::sar4(e.vx())));
        } else {
            anim_back(e);
            e.set_vy(0);
            e.set_sb(kRecordState, state & 0x7f);
            e.set_y(wrap16(e.y() - 0x10));
        }
        return;
    }
    if (wall != 0) {
        if ((state & 0x40) != 0) {
            anim_forward(e);
            e.set_sb(kRecordState, state | 0x80);
            e.set_vy(0xfff0);
            e.set_x(wrap16(e.x() + (as_signed(e.vx()) >> 2)));
            return;
        }
        e.set_vx(wrap16(-e.vx()));
        e.set_x(wrap16(e.x() + core::sar4(e.vx())));
    }
    settle_on_floor(e, under, above);
}

// cs:7cff: gone for good, unless its record says it may return.
void remove_enemy(const Enemy& e) {
    e.set_sb(kRecordAge, 0);
    e.r().set_w(wrap16(e.at + kFrame), kNone);
    e.set_sb(kRecordState, e.sb(kRecordState) & 0xfb);
    if ((e.sb(kRecordState) & 2) == 0) e.r().set_w(wrap16(e.spawn() + kRecordFrame), kNone);
}

// cs:8001: its timer, against its record's period. True once it's run out.
bool waited(const Enemy& e) {
    e.set_sb(kRecordAge, core::saturating_inc(e.sb(kRecordAge)));
    return (e.sb(kRecordAge) >> 2) >= e.sb(6);
}

// cs:7fd9: three links of its chain, from its anchor out to it.
void chain_links(const Enemy& e, std::uint8_t reach, std::uint8_t tag) {
    const auto gap = static_cast<std::uint8_t>(byte_signed(reach) >> 2);
    std::uint8_t along = gap;
    for (int i = 0; i < 3; ++i) {
        std::uint16_t slot = 0x7de6;
        while (e.r().w(slot) != kNone) slot = wrap16(slot + 6);
        e.r().set_w(slot, e.sw(kRecordX));
        e.r().set_w(wrap16(slot + 2), wrap16(e.sw(kRecordY) - 0x18));
        e.r().set_b(wrap16(slot + 5), along);
        e.r().set_b(wrap16(slot + 4), tag);
        along = static_cast<std::uint8_t>(along + gap);
    }
}

// cs:7b91: hangs until the player's near, drops on its chain to a floor, then walks at the player.
void dropper(const Enemy& e) {
    unload_if_far(e, e.x(), e.y());
    const std::uint8_t mode = e.mode();
    if (mode == 0) {
        if (!waited(e)) return;
        const auto far_off = static_cast<std::uint8_t>(core::sar4(wrap16(abs_of(wrap16(e.sw(kRecordX) - e.s.player_x)))));
        if (e.sb(0xd) < far_off) return;
        e.set_sb(kRecordState, e.sb(kRecordState) & 0xef);
        e.set_mode(1);
        e.set_vy(0x20);
        anim_forward(e);
    } else if (mode == 1) {
        chain_links(e, static_cast<std::uint8_t>(wrap16(e.y() - e.sw(kRecordY))), 0);
        const auto cell = static_cast<std::uint16_t>((core::sar4(e.y()) & 0xff) << 8 | (core::sar4(e.x()) & 0xff));
        if (e.data.byte(wrap16(kShapeAt + e.map.at(cell))) == 0) return;
        e.set_y(e.y() & 0xfff0);
        e.set_vy(0);
        e.set_mode(2);
        e.set_sb(kRecordState, e.sb(kRecordState) | 0x48);
        e.set_vx(as_signed(e.s.player_x) < as_signed(e.x()) ? 0xffd0 : 0x30);
        anim_forward(e);
    } else if (mode == 2) {
        if (as_signed(e.x()) < 0) e.set_vx(wrap16(-as_signed(e.vx())));
    } else if (mode == 0xff) {
        dying(e);
    }
}

// cs:7c2d: rises and falls on a chain.
void on_a_chain(const Enemy& e) {
    unload_if_far(e, e.x(), e.y());
    const std::uint8_t mode = e.mode();
    if (mode >= 2) {
        if (mode == 0xff) dying(e);
        return;
    }
    chain_links(e, static_cast<std::uint8_t>(wrap16(e.y() - e.sw(kRecordY))), 0);
    const int speed = byte_signed(e.sb(0xe)) << 4;
    const std::uint16_t depth = wrap16(e.y() - e.sw(kRecordY));
    if (mode == 0) {
        e.set_vy(wrap16(speed));
        if (byte_signed(e.sb(0xd)) >= byte_signed(static_cast<std::uint8_t>(depth))) return;
        e.set_mode(1);
        anim_forward(e);
    } else {
        e.set_vy(wrap16(-speed));
        if (as_signed(depth) >= 0) return;
        e.set_mode(0);
        anim_back(e);
    }
}

// cs:7b53: a swing's position, from the sine tables.
void swing_position(const Enemy& e) {
    const std::uint8_t angle = e.sb(0xf);
    const int reach = byte_signed(e.sb(0xd));
    const int sine = byte_signed(e.data.byte(wrap16(0x6f90 + angle))) >> 2;
    const int cosine = byte_signed(e.data.byte(wrap16(0x7090 + angle))) >> 2;
    e.set_x(wrap16((static_cast<std::int16_t>(sine * reach) >> 4) + e.sw(kRecordX)));
    e.set_y(wrap16((static_cast<std::int16_t>(cosine * reach) >> 4) + e.sw(kRecordY)));
    chain_links(e, e.sb(0xd), angle);
}

// cs:7adf: swings on a chain.
void swinging(const Enemy& e) {
    unload_if_far(e, e.sw(kRecordX), e.sw(kRecordY));
    const std::uint8_t mode = e.mode();
    if (mode == 0) {
        if (!waited(e)) return;
        const std::uint16_t drop = wrap16(e.y() - e.sw(kRecordY));
        chain_links(e, static_cast<std::uint8_t>(drop), 0);
        if (e.sb(0xd) > static_cast<std::uint8_t>(drop)) {
            e.set_y(wrap16(e.y() + 2));
        } else {
            e.set_mode(1);
        }
    } else if (mode == 1) {
        swing_position(e);
        e.set_sb(0xf, static_cast<std::uint8_t>(e.sb(0xf) + 4));
        if (e.sb(0xf) >= e.sb(0xe)) {
            e.set_sb(0xf, e.sb(0xe));
            e.set_mode(2);
        }
    } else if (mode == 2) {
        swing_position(e);
        const int pull = byte_signed(e.sb(0xf)) < 0 ? 1 : -1;
        e.set_sb(0x10, static_cast<std::uint8_t>(e.sb(0x10) + pull));
        e.set_sb(0xf, static_cast<std::uint8_t>(e.sb(0xf) + e.sb(0x10)));
    } else if (mode == 0xff) {
        dying(e);
    }
}

// cs:7827: leaps at the player.
void leap(const Enemy& e) {
    e.set_vy(wrap16(-(byte_signed(e.sb(0xe)) << 4)));
    const int across = byte_signed(e.sb(0xf)) << 4;
    e.set_vx(wrap16(as_signed(e.s.player_x) > as_signed(e.x()) ? across : -across));
    e.set_mode(0xa);
    e.set_sb(kRecordState, static_cast<std::uint8_t>((e.sb(kRecordState) & 0xd3) | 0x2c));
    anim_forward(e);
}

bool player_within_leap(const Enemy& e) {
    const int dx = abs_of(wrap16(e.s.player_x - e.x())) >> 4;
    if (e.sb(0xd) < static_cast<std::uint8_t>(dx)) return false;
    const int dy = abs_of(wrap16(e.s.player_y - e.y())) >> 4;
    return e.sb(0x10) >= static_cast<std::uint8_t>(dy);
}

// cs:77de: waits, then leaps.
void leaper(const Enemy& e) {
    unload_if_far(e, e.x(), e.y());
    if (e.vx() == 0) e.set_vx(as_signed(e.x()) <= as_signed(e.s.player_x) ? 1 : 0xffff);
    switch (e.mode()) {
        case 0:
            if (waited(e) && player_within_leap(e)) leap(e);
            break;
        case 0xa:
            if (as_signed(e.vy()) >= 0) {
                e.set_mode(0xb);
                anim_forward(e);
            }
            break;
        case 0xb:
            if (as_signed(e.vy()) <= 0) {
                e.set_mode(0xc);
                anim_back(e);
                anim_back(e);
                e.set_vx(0);
                e.set_sb(kRecordAge, 0);
            }
            break;
        case 0xc:
            if (waited(e)) leap(e);
            break;
        case 0xff: dying(e); break;
        default: break;
    }
}

// cs:773d: paces between two x positions, while the player's near enough.
void pacer(const Enemy& e) {
    const std::uint8_t flags = e.r().b(wrap16(e.at + kFlags));
    if ((flags & 0x20) == 0 && e.mode() != 0xff) {
        const int px = as_signed(e.s.player_x);
        const bool near_y = abs_of(wrap16(e.y() - e.s.player_y)) < 0xbe;
        const bool near_x = px < as_signed(e.sw(0xd)) ? px + 0x1e0 >= as_signed(e.sw(0xd)) : as_signed(e.sw(0xf)) + 0x1e0 > px;
        if (!near_y || !near_x) {
            e.r().set_w(wrap16(e.at + kFrame), kNone);
            e.set_sb(kRecordState, e.sb(kRecordState) & 0xfb);
            return;
        }
    }
    const std::uint8_t mode = e.mode();
    if (mode == 0xff) {
        dying(e);
        return;
    }
    if (mode > 1) return;
    const int pace = byte_signed(e.sb(0x11));
    e.set_vx(wrap16(pace));
    const int limit = e.sb(0x12);
    const int next = mode == 0 ? pace + 3 : pace - 3;
    if (mode == 0 ? next <= limit : next >= -limit) e.set_sb(0x11, static_cast<std::uint8_t>(next));
    if (mode == 0) {
        if (as_signed(e.x()) > as_signed(e.sw(0xf))) e.set_mode(1);
    } else if (as_signed(e.x()) <= as_signed(e.sw(0xd))) {
        e.set_mode(0);
    }
}

// cs:76b3: charging, while its breath lasts.
void charge(const Enemy& e, bool seen) {
    if (abs_of(e.vx()) < 0x10) {
        if (!seen) return;
        e.set_sb(kRecordState, 0xf);
        const int speed = e.sb(0xd);
        e.set_vx(wrap16(as_signed(e.x()) < as_signed(e.s.player_x) ? speed : -speed));
    }
    if ((e.s.frame_count & 3) != 0) return;
    e.set_sb(kRecordAge, static_cast<std::uint8_t>(e.sb(kRecordAge) - 1));
    if (e.sb(kRecordAge) != 0) return;
    e.set_mode(3);
    e.set_vy(0);
    e.set_vx(as_signed(e.vx()) < 0 ? 0xffff : 0);
    e.set_sb(kRecordState, 0x36);
    anim_forward(e);
}

// cs:7665: walks, charges when it sees the player, and tires.
void charger(const Enemy& e) {
    unload_if_far(e, e.x(), e.y());
    const std::uint8_t mode = e.mode();
    const bool seen = e.r().b(0xa340) != 0;
    if (rules_of(e.data).fear_ends_charge && e.s.shake_left != 0 && mode != 3 && mode != 0xff) e.set_sb(kRecordAge, 1);
    switch (mode) {
        case 0:
            e.set_sb(kRecordState, e.sb(kRecordState) | 0x18);
            if (e.vy() == 0) e.set_mode(1);
            break;
        case 1:
            if (e.vy() != 0) {
                e.set_mode(0);
            } else {
                e.set_sb(kRecordAge, 0x1e);
                e.set_mode(2);
                anim_forward(e);
            }
            break;
        case 2: charge(e, seen); break;
        case 3:
            if (seen) remove_enemy(e);
            break;
        case 0xff: dying(e); break;
        default: break;
    }
}

// cs:7a60: faces the player until near enough both ways, then swoops until level with them.
void swooper(const Enemy& e) {
    unload_if_far(e, e.x(), e.y());
    const std::uint8_t mode = e.mode();
    if (mode == 0) {
        e.set_vx(as_signed(e.x()) > as_signed(e.s.player_x) ? kNone : std::uint16_t{1});
        const int across = abs_of(wrap16(e.s.player_x - e.x())) >> 4;
        if (e.sb(0xd) < static_cast<std::uint8_t>(across)) return;
        const int down = abs_of(wrap16(e.s.player_y - e.y())) >> 4;
        if (e.sb(0xe) < static_cast<std::uint8_t>(down)) return;
        e.set_mode(0xa);
        const auto speed = static_cast<std::uint16_t>(e.sb(0xf) << 4);
        e.set_vy(speed);
        e.set_vx((e.vx() & 0x8000) != 0 ? wrap16(-speed) : speed);
    } else if (mode == 0xa) {
        if (abs_of(wrap16(e.y() - e.s.player_y)) > 8) return;
        anim_forward(e);
        e.set_mode(0xb);
        e.set_vy(0);
    } else if (mode == 0xff) {
        dying(e);
    }
}

// cs:7898: faces the player until near enough across, then runs that way and doesn't stop.
void runner(const Enemy& e) {
    unload_if_far(e, e.x(), e.y());
    const std::uint8_t mode = e.mode();
    if (mode == 0) {
        e.set_vx(as_signed(e.x()) > as_signed(e.s.player_x) ? kNone : std::uint16_t{1});
        const int across = abs_of(wrap16(e.s.player_x - e.x())) >> 4;
        if (e.sb(0xd) < static_cast<std::uint8_t>(across)) return;
        e.set_mode(0xa);
        const auto speed = static_cast<std::uint16_t>(byte_signed(e.sb(0xe)) * 16);
        e.set_vy(speed);
        e.set_vx((e.vx() & 0x5000) != 0 ? wrap16(-speed) : speed);
        anim_forward(e);
    } else if (mode == 0xff) {
        dying(e);
    }
}

// cs:7c90: drops in from above the player once its timer's run, and walks at them on landing.
void faller(const Enemy& e) {
    unload_if_far(e, e.x(), e.y());
    const std::uint8_t mode = e.mode();
    if (mode == 0) {
        if (!waited(e)) return;
        if (as_signed(wrap16(e.y() - e.s.player_y)) >= 0xb0) {
            remove_enemy(e);
            return;
        }
        e.set_sb(kRecordState, e.sb(kRecordState) | 8);
        e.set_mode(1);
    } else if (mode == 1) {
        if (e.vy() != 0) return;
        e.set_mode(2);
        e.set_vx(as_signed(e.x()) < as_signed(e.s.player_x) ? 0x20 : 0xffe0);
        anim_forward(e);
    } else if (mode == 0xff) {
        dying(e);
    }
}

// The table at cs:6aa9.
Step behave(const Enemy& e) {
    switch (e.sb(kRecordKind) & 0x7f) {
        case 0: faller(e); return Step::Done;
        case 1: unload_if_far(e, e.x(), e.y()); return Step::Done;  // cs:7c8c
        case 2: on_a_chain(e); return Step::Done;
        case 3: dropper(e); return Step::Done;
        case 4: swinging(e); return Step::Done;
        case 5: swooper(e); return Step::Done;
        case 6: hoverer(e); return Step::Done;
        case 7: runner(e); return Step::Done;
        case 8: leaper(e); return Step::Done;
        case 9: pacer(e); return Step::Done;
        case 0xa: charger(e); return Step::Done;
        case 0xb: popper(e); return Step::Done;
        case 0xc: crosser(e); return Step::Done;
        default: return not_written(e.s, 0x6aa9);
    }
}

// cs:6881: the next animation frame, or the hit one while the player's blinking.
void animate_enemy(const Enemy& e) {
    Records& r = e.r();
    std::uint16_t a = r.w(wrap16(e.at + kAnim));
    while (as_signed(e.data.word(a)) < 0) a = wrap16(a + e.data.word(a));
    const std::uint16_t entry = e.data.word(a);
    r.set_b(0xa340, static_cast<std::uint8_t>((entry >> 8 & 0xe0) | (e.s.invincible_left & 0xff)));
    std::uint16_t frame = wrap16((entry & 0x1fff) + 0x138);
    bool stays = false;
    if (e.s.invincible_left != 0) {
        if (e.s.invincible_left == 7) e.s.shake_left = 9;
        frame &= 0x1fff;
        for (std::uint16_t t = 0xa801; frame >= e.data.word(t); t = wrap16(t + 6)) {
            if (frame <= e.data.word(wrap16(t + 2))) {
                frame = wrap16(e.data.word(wrap16(t + 4)) + 0x35);
                stays = true;
                break;
            }
        }
    }
    if (!stays) r.set_w(wrap16(e.at + kAnim), wrap16(a + 2));
    const auto facing = static_cast<std::uint16_t>((r.b(wrap16(e.at + 9)) & 0x80) << 8);
    const std::uint16_t kept = r.w(wrap16(e.at + kFrame)) & 0x6000;
    r.set_w(wrap16(e.at + kFrame), static_cast<std::uint16_t>(kept | (frame & 0x1fff) | facing));
}

Step update_enemy(const Enemy& e) {
    e.set_y(wrap16(e.y() + core::sar4(e.vy())));
    if (e.vx() != kNone) e.set_x(wrap16(e.x() + core::sar4(e.vx())));
    if ((e.sb(kRecordState) & 8) != 0) collide_enemy(e);
    animate_enemy(e);
    return behave(e);
}

}  // namespace

// cs:7cda: dying, it falls off the screen.
void dying(const Enemy& e) {
    if ((e.sb(kRecordState) & 1) == 0) {
        remove_enemy(e);
        return;
    }
    if ((e.r().b(wrap16(e.at + kFlags)) & 0x20) == 0 && as_signed(e.s.player_y) < as_signed(e.y())) {
        remove_enemy(e);
        return;
    }
    if (as_signed(e.vy()) < 0xf0) e.set_vy(wrap16(e.vy() + 0xf));
}

// cs:8089: too far from the player, it unloads. Enhanced's wider view lets one come in past the original's reach, so the same surplus
// keeps it loaded until it's past the picture.
void unload_if_far(const Enemy& e, std::uint16_t x, std::uint16_t y) {
    if (e.mode() == 0xff || (e.r().b(wrap16(e.at + kFlags)) & 0x20) != 0) return;
    const int across = 0x140 + (e.s.spawn_view.left + e.s.spawn_view.right) * kTilePixels;
    const int down = 0x12c + (e.s.spawn_view.up + e.s.spawn_view.down) * kTilePixels;
    if (abs_of(wrap16(x - e.s.player_x)) <= across && abs_of(wrap16(y - e.s.player_y)) <= down) return;
    if (e.mode() >= 0xa) {
        remove_enemy(e);
        return;
    }
    e.r().set_w(wrap16(e.at + kFrame), kNone);
    e.set_sb(kRecordState, e.sb(kRecordState) & 0xfb);
    e.set_sb(kRecordAge, 0);
}

Step run_enemies(State& s, const ProgramData& data, MapView map) {
    if (s.records.b(kBossKind) != kNoBoss) run_boss(s, data, map);
    run_special_enemy(s, data, map);
    for (int i = 0; i < kEnemyCount; ++i) {
        const auto at = static_cast<std::uint16_t>(kEnemies + i * kStride);
        if (s.records.w(wrap16(at + kFrame)) == kNone) continue;
        if (update_enemy(Enemy(s, data, map, at)) == Step::NotWritten) return Step::NotWritten;
    }
    return spawn_enemies(s, data, map);
}

}  // namespace systems
