// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <array>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "presentation/input/action_map.hpp"

namespace presentation {

// A gamepad's half of the action table (action_map.hpp), after Olduvai's model: a button is bound to an action, and what it does
// depends on whether a menu is up. Buttons are SDL's names, by position ("a" is the bottom face button on every pad). Pure, with no
// SDL: gamepad.cpp names the events.
struct PadConfig {
    std::array<BindingList, kActionKeys.size()> buttons;  // by the table's rows
    int deadzone = 8000;
};

// From the pad_* settings; one with no button named in it keeps its default.
PadConfig pad_config(const std::map<std::string, std::string>& settings);
// The names a binding can hold.
bool is_pad_button(const std::string& name);

enum class PadContext { Menu, Play };

inline constexpr std::uint8_t kPadReleased = 0x80;

// The action a press of `name` is there, the modifier held or not; nullptr for none.
const ActionKeys* pad_action(const std::string& name, PadContext context, const PadConfig& config, bool modifier);

// What's held, so that a button lets go of the code it pressed, whatever's on screen by then, and a direction held on both the
// d-pad and the stick is one key.
class PadState {
public:
    explicit PadState(PadConfig config = pad_config({})) : config_(std::move(config)) {}
    void configure(PadConfig config) { config_ = std::move(config); }

    void button(const std::string& name, bool down, PadContext context, std::vector<std::uint8_t>& codes);
    enum class From { Dpad, Stick };
    void direction(Action which, From from, bool on, std::vector<std::uint8_t>& codes);
    // The stick's place, as the four directions past the dead zone.
    void stick(int x, int y, std::vector<std::uint8_t>& codes);

private:
    bool modifier_held() const;

    PadConfig config_;
    std::map<std::string, std::uint8_t> held_;  // each button down, and the code it sent, if it sent one
    std::array<std::array<bool, 2>, 4> directions_{};
};

}  // namespace presentation
