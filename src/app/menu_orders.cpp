// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "app/menu_orders.hpp"

#include "presentation/input/action_map.hpp"
#include "systems/entities.hpp"
#include "systems/warps.hpp"

namespace app {

using namespace presentation;

std::vector<std::uint8_t> orders_from(GameMenu& menu) {
    switch (menu.asked()) {
        case MenuAsked::ToTitle: return {kMenuToTitle};
        case MenuAsked::Restart: return {kMenuRestart};
        case MenuAsked::Save: return {kQuicksave};
        case MenuAsked::Load: return {kQuickload};
        case MenuAsked::Start: return {menu.start_expert() ? kMenuStartExpert : kMenuStartBeginner, static_cast<std::uint8_t>(menu.start_level())};
        default: return {};
    }
}

std::vector<std::uint8_t> cheat_orders_from(GameMenu& menu, const core::Cheats& now) {
    std::vector<std::uint8_t> orders;
    if (menu.god() != static_cast<int>(now.god)) orders.insert(orders.end(), {kMenuCheat, static_cast<std::uint8_t>(kCheatGodOff + menu.god())});
    if (menu.endless_lives() != now.endless_lives) orders.insert(orders.end(), {kMenuCheat, menu.endless_lives() ? kCheatLivesEndless : kCheatLivesCounted});
    switch (menu.asked()) {
        case MenuAsked::Lights: orders.insert(orders.end(), {kMenuCheat, kCheatLights}); break;
        case MenuAsked::Finish: orders.insert(orders.end(), {kMenuCheat, kCheatFinish}); break;
        case MenuAsked::Refill: orders.push_back(kCheatRefill); break;
        case MenuAsked::BeatBoss: orders.push_back(kCheatBeatBoss); break;
        case MenuAsked::Warp: orders.insert(orders.end(), {kMenuWarp, static_cast<std::uint8_t>(menu.warp_level())}); break;
        case MenuAsked::Spawn: orders.insert(orders.end(), {kMenuSpawn, static_cast<std::uint8_t>(menu.spawn_place())}); break;
        default: break;
    }
    return orders;
}

bool MenuOrders::is_order(std::uint8_t code) { return (code >= kMenuFirst && code <= kMenuLast) || code == kMenuCheat || code == kQuicksave || code == kQuickload; }

namespace {
void set_cheat(core::State& s, std::uint8_t which) {
    if (which <= kCheatGodUntouchable) s.cheat.god = static_cast<core::God>(which);
    if (which == kCheatLivesCounted || which == kCheatLivesEndless) s.cheat.endless_lives = which == kCheatLivesEndless;
    if (which == kCheatLights) systems::switch_lights(s);
    if (which == kCheatFinish) systems::finish_level(s);
}
}  // namespace

void MenuOrders::take(std::uint8_t code) {
    const std::uint8_t which_for = which_for_;
    which_for_ = 0;
    switch (which_for) {
        case 0: break;
        case kMenuStartBeginner:
        case kMenuStartExpert:
            start_level_ = code;
            start_expert_ = which_for == kMenuStartExpert;
            return;
        case kMenuWarp: warp_level_ = code; return;
        case kMenuCheat: cheats_.push_back(code); return;
        default: spawn_place_ = code; return;
    }
    keep_ = keep_ || code == kQuicksave;
    go_back_ = go_back_ || code == kQuickload;
    to_title_ = to_title_ || code == kMenuToTitle;
    restart_ = restart_ || code == kMenuRestart;
    if (code >= kMenuStartBeginner && code <= kMenuCheat) which_for_ = code;
}

const char* MenuOrders::carry_out(Session& game) {
    const char* told = nullptr;
    if (keep_) {
        const Session::Kept_ kept = game.keep();
        told = kept == Session::Kept_::ToFile ? "Saved" : kept == Session::Kept_::ForNow ? "Saved for now" : "Can't save here";
    }
    if (go_back_) told = game.go_back() ? "Loaded" : game.save_unreadable() ? "Can't read the save" : "Nothing saved";
    if (to_title_) game.leave_to_title();
    if (restart_) game.go_to_level(game.level_index());
    if (start_level_ >= 0) game.start_game(start_level_, start_expert_);
    if (warp_level_ >= 0) game.go_to_level(warp_level_);
    if (spawn_place_ >= 0 && static_cast<std::size_t>(spawn_place_) < systems::kCheatPickups.size()) systems::spawn_cheat_pickup(game.state(), systems::kCheatPickups[static_cast<std::size_t>(spawn_place_)]);
    for (const std::uint8_t which : cheats_) set_cheat(game.state(), which);
    *this = MenuOrders{};
    return told;
}

}  // namespace app
