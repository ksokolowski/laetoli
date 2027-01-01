// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "presentation/input/gamepad.hpp"

#include <cstdio>

namespace presentation {
namespace {

constexpr Sint16 kTriggerPressed = 16384;  // a trigger is a button, down past half its travel

}  // namespace

Gamepad::Gamepad(const std::map<std::string, std::string>& settings) : state_(pad_config(settings)) {
    // Face buttons by position on every pad: SDL would otherwise name a Switch-type pad's by its letters.
    SDL_SetHint(SDL_HINT_GAMECONTROLLER_USE_BUTTON_LABELS, "0");
    if (SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) != 0) {
        std::fprintf(stderr, "gamepad: controllers couldn't be started (%s), so it's the keyboard alone\n", SDL_GetError());
        return;
    }
    started_ = true;
    open_first();
}

Gamepad::~Gamepad() {
    if (pad_ != nullptr) SDL_GameControllerClose(pad_);
    if (started_) SDL_QuitSubSystem(SDL_INIT_GAMECONTROLLER);
}

void Gamepad::open_first() {
    if (pad_ != nullptr) return;
    for (int i = 0; i < SDL_NumJoysticks(); ++i) {
        if (SDL_IsGameController(i) == SDL_FALSE) continue;
        pad_ = SDL_GameControllerOpen(i);
        if (pad_ != nullptr) {
            std::fprintf(stderr, "gamepad: %s\n", SDL_GameControllerName(pad_));
            return;
        }
    }
}

void Gamepad::closed(SDL_JoystickID which) {
    if (pad_ == nullptr || which != SDL_JoystickInstanceID(SDL_GameControllerGetJoystick(pad_))) return;
    SDL_GameControllerClose(pad_);
    pad_ = nullptr;
    open_first();
}

void Gamepad::named(const std::string& name, bool down, PadContext context, std::vector<std::uint8_t>& codes) {
    if (capturing_ && down) {
        if (captured_.empty()) captured_ = name;
        return;
    }
    state_.button(name, down, context, codes);
}

void Gamepad::on_button(Uint8 button, bool down, PadContext context, std::vector<std::uint8_t>& codes) {
    switch (button) {
        case SDL_CONTROLLER_BUTTON_DPAD_LEFT: state_.direction(Action::Left, PadState::From::Dpad, down, codes); return;
        case SDL_CONTROLLER_BUTTON_DPAD_RIGHT: state_.direction(Action::Right, PadState::From::Dpad, down, codes); return;
        case SDL_CONTROLLER_BUTTON_DPAD_UP: state_.direction(Action::Up, PadState::From::Dpad, down, codes); return;
        case SDL_CONTROLLER_BUTTON_DPAD_DOWN: state_.direction(Action::Down, PadState::From::Dpad, down, codes); return;
        default: break;
    }
    const char* name = SDL_GameControllerGetStringForButton(static_cast<SDL_GameControllerButton>(button));
    if (name != nullptr) named(name, down, context, codes);
}

void Gamepad::on_axis(Uint8 axis, Sint16 value, PadContext context, std::vector<std::uint8_t>& codes) {
    if (axis == SDL_CONTROLLER_AXIS_LEFTX || axis == SDL_CONTROLLER_AXIS_LEFTY) {
        (axis == SDL_CONTROLLER_AXIS_LEFTX ? stick_x_ : stick_y_) = value;
        state_.stick(stick_x_, stick_y_, codes);
        return;
    }
    if (axis != SDL_CONTROLLER_AXIS_TRIGGERLEFT && axis != SDL_CONTROLLER_AXIS_TRIGGERRIGHT) return;
    const int which = axis == SDL_CONTROLLER_AXIS_TRIGGERLEFT ? 0 : 1;
    const bool down = value > kTriggerPressed;
    if (down == trigger_down_[which]) return;
    trigger_down_[which] = down;
    named(which == 0 ? "lefttrigger" : "righttrigger", down, context, codes);
}

bool Gamepad::handle(const SDL_Event& event, bool in_menu, std::vector<std::uint8_t>* codes) {
    std::vector<std::uint8_t> nowhere;
    std::vector<std::uint8_t>& out = codes != nullptr ? *codes : nowhere;
    const PadContext context = in_menu ? PadContext::Menu : PadContext::Play;
    switch (event.type) {
        case SDL_CONTROLLERDEVICEADDED: open_first(); return true;
        case SDL_CONTROLLERDEVICEREMOVED: closed(event.cdevice.which); return true;
        case SDL_CONTROLLERBUTTONDOWN:
        case SDL_CONTROLLERBUTTONUP: on_button(event.cbutton.button, event.type == SDL_CONTROLLERBUTTONDOWN, context, out); return true;
        case SDL_CONTROLLERAXISMOTION: on_axis(event.caxis.axis, event.caxis.value, context, out); return true;
        default: return false;
    }
}

}  // namespace presentation
