// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <SDL.h>

#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <vector>

#include "presentation/input/pad_map.hpp"

namespace presentation {

// A game controller, read as SDL names its buttons, by position. The first one found is used, and another when it goes. With none,
// or if SDL can't start its controllers, the keyboard is all there is.
class Gamepad {
public:
    explicit Gamepad(const std::map<std::string, std::string>& settings);
    ~Gamepad();
    Gamepad(const Gamepad&) = delete;
    Gamepad& operator=(const Gamepad&) = delete;

    void configure(const std::map<std::string, std::string>& settings) { state_.configure(pad_config(settings)); }
    // A controller's event, as the codes it sends, if there's anywhere to put them. False if it's some other event.
    bool handle(const SDL_Event& event, bool in_menu, std::vector<std::uint8_t>* codes);
    bool connected() const { return pad_ != nullptr; }
    // While a menu's row waits for a button, the next one pressed is caught by name and does nothing. The d-pad isn't one.
    void capture(bool on) { capturing_ = on; }
    std::string take_captured() { return std::exchange(captured_, std::string()); }

private:
    void open_first();
    void closed(SDL_JoystickID which);
    void on_button(Uint8 button, bool down, PadContext context, std::vector<std::uint8_t>& codes);
    void named(const std::string& name, bool down, PadContext context, std::vector<std::uint8_t>& codes);
    void on_axis(Uint8 axis, Sint16 value, PadContext context, std::vector<std::uint8_t>& codes);

    PadState state_;
    SDL_GameController* pad_ = nullptr;
    bool started_ = false;
    bool capturing_ = false;
    std::string captured_;
    int stick_x_ = 0;
    int stick_y_ = 0;
    bool trigger_down_[2] = {false, false};
};

}  // namespace presentation
