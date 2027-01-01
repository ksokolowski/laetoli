// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstdint>
#include <vector>

#include "app/game_menu.hpp"
#include "app/session.hpp"

namespace app {

// What a menu asked of the game, as the codes that go in the log. A replay sends them as keys, so it does the same with no menu.
std::vector<std::uint8_t> orders_from(GameMenu& menu);
// The cheats' part, which only count in a level with cheats on. What's set is compared with what the game has now.
std::vector<std::uint8_t> cheat_orders_from(GameMenu& menu, const core::Cheats& now);

// Those codes as they arrive, held for the frame's end, as a level can't change midway.
class MenuOrders {
public:
    static bool is_order(std::uint8_t code);
    bool expects_which() const { return which_for_ != 0; }
    void take(std::uint8_t code);
    // What it did that a player would want told, or nothing.
    const char* carry_out(Session& game);

private:
    bool to_title_ = false;
    bool restart_ = false;
    bool start_expert_ = false;
    int start_level_ = -1;
    int warp_level_ = -1;
    int spawn_place_ = -1;
    bool keep_ = false;
    bool go_back_ = false;
    std::vector<std::uint8_t> cheats_;
    std::uint8_t which_for_ = 0;  // the code whose "which" comes next
};

}  // namespace app
