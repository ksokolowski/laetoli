// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "doctest.h"
#include "presentation/input/pad_map.hpp"

using namespace presentation;

namespace {

using Codes = std::vector<std::uint8_t>;
constexpr std::uint8_t kUp = 0x48, kLeft = 0x4b, kJump = 0x10, kAttack = 0x39, kEsc = 0x01, kEnter = 0x1c, kCheats = 0x7c, kBugReport = 0x75;
std::uint8_t let_go(std::uint8_t code) { return code | kPadReleased; }

Action action_of(const std::string& name, PadContext context, bool modifier = false) {
    const ActionKeys* row = pad_action(name, context, pad_config({}), modifier);
    return row != nullptr ? row->action : Action::GameKey;
}

}  // namespace

TEST_CASE("pad: a button is an action by where it's pressed") {
    CHECK(action_of("a", PadContext::Play) == Action::Jump);
    CHECK(action_of("x", PadContext::Play) == Action::Attack);
    CHECK(action_of("start", PadContext::Play) == Action::Menu);
    CHECK(action_of("b", PadContext::Play) == Action::GameKey);  // nothing: back is a menu's
    CHECK(action_of("a", PadContext::Menu) == Action::Confirm);
    CHECK(action_of("b", PadContext::Menu) == Action::Back);
    CHECK(action_of("start", PadContext::Menu) == Action::Menu);  // which is Esc there too
    CHECK(action_of("x", PadContext::Menu) == Action::GameKey);
}

TEST_CASE("pad: with the modifier held the buttons are the shortcuts', and the modifier is nothing itself") {
    CHECK(action_of("y", PadContext::Play, true) == Action::Cheats);
    CHECK(action_of("x", PadContext::Play, true) == Action::Report);
    CHECK(action_of("a", PadContext::Play, true) == Action::GameKey);
    CHECK(action_of("start", PadContext::Play, true) == Action::GameKey);  // left to the firmware
    CHECK(action_of("back", PadContext::Play) == Action::GameKey);
    CHECK(action_of("back", PadContext::Menu) == Action::GameKey);
}

TEST_CASE("pad: each action sends its own code, and jump isn't the d-pad's up") {
    PadState pad;
    Codes codes;
    pad.button("a", true, PadContext::Play, codes);
    pad.direction(Action::Up, PadState::From::Dpad, true, codes);
    pad.button("a", false, PadContext::Play, codes);
    pad.direction(Action::Up, PadState::From::Dpad, false, codes);
    CHECK(codes == Codes{kJump, kUp, let_go(kJump), let_go(kUp)});
}

TEST_CASE("pad: a button lets go of what it pressed, whatever is up by then") {
    PadState pad;
    Codes codes;
    pad.button("x", true, PadContext::Play, codes);   // attack
    pad.button("x", false, PadContext::Menu, codes);  // a menu opened meanwhile
    pad.button("a", true, PadContext::Menu, codes);   // confirm
    pad.button("a", false, PadContext::Play, codes);
    CHECK(codes == Codes{kAttack, let_go(kAttack), kEnter, let_go(kEnter)});
}

TEST_CASE("pad: a button that did nothing lets go of nothing") {
    PadState pad;
    Codes codes;
    pad.button("x", true, PadContext::Menu, codes);
    pad.button("x", false, PadContext::Menu, codes);
    pad.button("leftstick", true, PadContext::Play, codes);
    pad.button("leftstick", false, PadContext::Play, codes);
    CHECK(codes.empty());
}

TEST_CASE("pad: the shortcuts, held with the modifier") {
    PadState pad;
    Codes codes;
    pad.button("back", true, PadContext::Play, codes);
    pad.button("y", true, PadContext::Play, codes);
    pad.button("y", false, PadContext::Play, codes);
    pad.button("x", true, PadContext::Play, codes);
    pad.button("x", false, PadContext::Play, codes);
    pad.button("back", false, PadContext::Play, codes);
    pad.button("x", true, PadContext::Play, codes);
    CHECK(codes == Codes{kCheats, let_go(kCheats), kBugReport, let_go(kBugReport), kAttack});
}

TEST_CASE("pad: a direction held on the d-pad and the stick is one key") {
    PadState pad;
    Codes codes;
    pad.direction(Action::Left, PadState::From::Dpad, true, codes);
    pad.stick(-20000, 0, codes);
    pad.direction(Action::Left, PadState::From::Dpad, false, codes);
    CHECK(codes == Codes{kLeft});
    pad.stick(0, 0, codes);
    CHECK(codes == Codes{kLeft, let_go(kLeft)});
}

TEST_CASE("pad: the stick inside its dead zone is nothing, and past it a direction") {
    PadState pad;
    Codes codes;
    pad.stick(7000, -7000, codes);
    CHECK(codes.empty());
    pad.stick(0, -9000, codes);
    CHECK(codes == Codes{kUp});
}

TEST_CASE("pad: the settings bind buttons to actions, and a setting naming none keeps the default") {
    const PadConfig config = pad_config({{"pad_jump", "b,y"}, {"pad_attack", "nothing"}, {"pad_deadzone", "12000"}});
    CHECK(pad_action("b", PadContext::Play, config, false)->action == Action::Jump);
    CHECK(pad_action("y", PadContext::Play, config, false)->action == Action::Jump);
    CHECK(pad_action("a", PadContext::Play, config, false) == nullptr);
    CHECK(pad_action("x", PadContext::Play, config, false)->action == Action::Attack);
    CHECK(config.deadzone == 12000);
    CHECK(pad_config({{"pad_deadzone", "5"}}).deadzone == 8000);
}

TEST_CASE("pad: every bound action has a setting, a code and buttons that are a pad's") {
    for (const ActionKeys& row : kActionKeys) {
        if (row.pad == PadIn::Never) continue;
        CHECK(row.pad_setting != nullptr);
        if (row.pad != PadIn::Held) CHECK(row.codes[0] != 0);
        for (const std::string& name : split_binding(row.pad_defaults)) CHECK(is_pad_button(name));
    }
    CHECK(kEsc == keys_of(Action::Menu).codes[0]);
}
