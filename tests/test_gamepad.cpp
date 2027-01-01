// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include <SDL.h>

#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "doctest.h"
#include "presentation/input/gamepad.hpp"

using presentation::Action;
using presentation::Gamepad;
using presentation::kPadReleased;

namespace {

using Codes = std::vector<std::uint8_t>;
using Settings = std::map<std::string, std::string>;

std::uint8_t code(Action action) { return presentation::keys_of(action).codes[0]; }
std::uint8_t let_go(Action action) { return code(action) | kPadReleased; }

SDL_Event button(SDL_GameControllerButton which, bool down) {
    SDL_Event event{};
    event.type = down ? SDL_CONTROLLERBUTTONDOWN : SDL_CONTROLLERBUTTONUP;
    event.cbutton.button = static_cast<Uint8>(which);
    return event;
}

SDL_Event axis(SDL_GameControllerAxis which, int value) {
    SDL_Event event{};
    event.type = SDL_CONTROLLERAXISMOTION;
    event.caxis.axis = static_cast<Uint8>(which);
    event.caxis.value = static_cast<Sint16>(value);
    return event;
}

// What the pad sends for these events, in play or in a menu.
Codes sent(Gamepad& pad, const std::vector<SDL_Event>& events, bool in_menu = false) {
    Codes codes;
    for (const SDL_Event& event : events) CHECK(pad.handle(event, in_menu, &codes));
    return codes;
}

// Every event SDL has waiting, given to the pad.
Codes pumped(Gamepad& pad) {
    Codes codes;
    SDL_JoystickUpdate();
    SDL_Event event;
    while (SDL_PollEvent(&event) != 0) pad.handle(event, false, &codes);
    return codes;
}

// One of SDL's own virtual controllers, plugged in. By its ID: an older SDL puts a new one first in its list, a newer one last.
SDL_JoystickID plug_in() {
    const int at = SDL_JoystickAttachVirtual(SDL_JOYSTICK_TYPE_GAMECONTROLLER, SDL_CONTROLLER_AXIS_MAX, SDL_CONTROLLER_BUTTON_MAX, 0);
    REQUIRE(at >= 0);
    REQUIRE(SDL_IsGameController(at) == SDL_TRUE);
    return SDL_JoystickGetDeviceInstanceID(at);
}

int place_of(SDL_JoystickID id) {
    int at = 0;
    while (at < SDL_NumJoysticks() && SDL_JoystickGetDeviceInstanceID(at) != id) ++at;
    REQUIRE(at < SDL_NumJoysticks());
    return at;
}

}  // namespace

TEST_CASE("gamepad: a button's event sends its action's code, by what's on screen") {
    Gamepad pad(Settings{});
    CHECK(sent(pad, {button(SDL_CONTROLLER_BUTTON_A, true), button(SDL_CONTROLLER_BUTTON_A, false)}) == Codes{code(Action::Jump), let_go(Action::Jump)});
    CHECK(sent(pad, {button(SDL_CONTROLLER_BUTTON_A, true), button(SDL_CONTROLLER_BUTTON_A, false)}, true) == Codes{code(Action::Confirm), let_go(Action::Confirm)});
    CHECK(sent(pad, {button(SDL_CONTROLLER_BUTTON_GUIDE, true), button(SDL_CONTROLLER_BUTTON_GUIDE, false)}).empty());
}

TEST_CASE("gamepad: the d-pad is the four directions, each its own") {
    Gamepad pad(Settings{});
    const std::map<SDL_GameControllerButton, Action> directions{{SDL_CONTROLLER_BUTTON_DPAD_LEFT, Action::Left}, {SDL_CONTROLLER_BUTTON_DPAD_RIGHT, Action::Right}, {SDL_CONTROLLER_BUTTON_DPAD_UP, Action::Up}, {SDL_CONTROLLER_BUTTON_DPAD_DOWN, Action::Down}};
    for (const auto& [which, action] : directions) CHECK(sent(pad, {button(which, true), button(which, false)}) == Codes{code(action), let_go(action)});
}

TEST_CASE("gamepad: the left stick's two axes are one place, and the right stick is nothing") {
    Gamepad pad(Settings{});
    CHECK(sent(pad, {axis(SDL_CONTROLLER_AXIS_LEFTX, -20000)}) == Codes{code(Action::Left)});
    CHECK(sent(pad, {axis(SDL_CONTROLLER_AXIS_LEFTY, 20000)}) == Codes{code(Action::Down)});  // and left is still held
    CHECK(sent(pad, {axis(SDL_CONTROLLER_AXIS_LEFTX, 0)}) == Codes{let_go(Action::Left)});
    CHECK(sent(pad, {axis(SDL_CONTROLLER_AXIS_LEFTY, 0)}) == Codes{let_go(Action::Down)});
    CHECK(sent(pad, {axis(SDL_CONTROLLER_AXIS_RIGHTX, -20000), axis(SDL_CONTROLLER_AXIS_RIGHTY, 20000)}).empty());
}

TEST_CASE("gamepad: a trigger is a button, once, past half its travel") {
    Gamepad pad(Settings{{"pad_jump", "lefttrigger"}, {"pad_attack", "righttrigger"}});
    CHECK(sent(pad, {axis(SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 16384)}).empty());
    CHECK(sent(pad, {axis(SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 16385), axis(SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 32767)}) == Codes{code(Action::Attack)});
    CHECK(sent(pad, {axis(SDL_CONTROLLER_AXIS_TRIGGERLEFT, 32767)}) == Codes{code(Action::Jump)});
    CHECK(sent(pad, {axis(SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 0)}) == Codes{let_go(Action::Attack)});
}

TEST_CASE("gamepad: new settings are the buttons from then on") {
    Gamepad pad(Settings{});
    pad.configure(Settings{{"pad_jump", "b"}});
    CHECK(sent(pad, {button(SDL_CONTROLLER_BUTTON_B, true)}) == Codes{code(Action::Jump)});
    CHECK(sent(pad, {button(SDL_CONTROLLER_BUTTON_A, true)}).empty());
}

TEST_CASE("gamepad: a menu's row waiting for a button gets the first one's name, and it does nothing else") {
    Gamepad pad(Settings{});
    pad.capture(true);
    CHECK(sent(pad, {button(SDL_CONTROLLER_BUTTON_DPAD_UP, true)}, true) == Codes{code(Action::Up)});  // the d-pad still moves
    CHECK(pad.take_captured().empty());
    CHECK(sent(pad, {button(SDL_CONTROLLER_BUTTON_Y, true), button(SDL_CONTROLLER_BUTTON_Y, false), button(SDL_CONTROLLER_BUTTON_A, true)}, true).empty());
    CHECK(pad.take_captured() == "y");
    CHECK(pad.take_captured().empty());  // taken once
    CHECK(sent(pad, {axis(SDL_CONTROLLER_AXIS_TRIGGERLEFT, 32767)}, true).empty());
    CHECK(pad.take_captured() == "lefttrigger");
    pad.capture(false);
    CHECK(sent(pad, {button(SDL_CONTROLLER_BUTTON_A, true)}, true) == Codes{code(Action::Confirm)});
}

TEST_CASE("gamepad: another event isn't its own, and one with nowhere for its codes is") {
    Gamepad pad(Settings{});
    Codes codes;
    SDL_Event key{};
    key.type = SDL_KEYDOWN;
    CHECK_FALSE(pad.handle(key, false, &codes));
    CHECK(codes.empty());
    CHECK(pad.handle(button(SDL_CONTROLLER_BUTTON_A, true), false, nullptr));
}

// With virtual controllers, so no hardware: found when plugged in, read, and the next one taken when the first goes.
TEST_CASE("gamepad: one plugged in is used, and another when it goes") {
    Gamepad pad(Settings{});
    if (SDL_NumJoysticks() != 0) {
        MESSAGE("a real controller is plugged in, which this would mistake for its own");
        return;
    }
    CHECK_FALSE(pad.connected());
    const SDL_JoystickID first = plug_in();
    pumped(pad);
    REQUIRE(pad.connected());
    const SDL_JoystickID second = plug_in();
    SDL_Joystick* held = SDL_JoystickOpen(place_of(second));
    REQUIRE(held != nullptr);
    pumped(pad);

    REQUIRE(SDL_JoystickDetachVirtual(place_of(first)) == 0);
    pumped(pad);
    CHECK(pad.connected());
    SDL_JoystickSetVirtualButton(held, SDL_CONTROLLER_BUTTON_A, 1);
    CHECK(pumped(pad) == Codes{code(Action::Jump)});

    SDL_JoystickClose(held);
    REQUIRE(SDL_JoystickDetachVirtual(place_of(second)) == 0);
    pumped(pad);
    CHECK_FALSE(pad.connected());
}
