// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "presentation/input/pad_map.hpp"

#include <algorithm>
#include <cstdlib>

namespace presentation {
namespace {

bool holds(const BindingList& names, const std::string& name) { return std::find(names.begin(), names.end(), name) != names.end(); }

constexpr std::array<const char*, 12> kButtons{"a", "b", "x", "y", "leftshoulder", "rightshoulder", "lefttrigger", "righttrigger", "back", "start", "leftstick", "rightstick"};

bool applies(PadIn pad, PadContext context, bool modifier) {
    if (context == PadContext::Menu) return pad == PadIn::Menu || pad == PadIn::Both;
    if (modifier) return pad == PadIn::PlayModified;
    return pad == PadIn::Play || pad == PadIn::Both;
}

}  // namespace

bool is_pad_button(const std::string& name) {
    return std::any_of(kButtons.begin(), kButtons.end(), [&](const char* button) { return name == button; });
}

PadConfig pad_config(const std::map<std::string, std::string>& settings) {
    PadConfig config;
    for (std::size_t i = 0; i < kActionKeys.size(); ++i) {
        const ActionKeys& row = kActionKeys[i];
        if (row.pad == PadIn::Never) continue;
        config.buttons[i] = split_binding(row.pad_defaults);
        const auto found = settings.find(row.pad_setting);
        if (found == settings.end()) continue;
        BindingList given = valid_bindings(found->second, is_pad_button);
        if (!given.empty()) config.buttons[i] = std::move(given);
    }
    const auto zone = settings.find("pad_deadzone");
    if (zone != settings.end()) {
        const long value = std::strtol(zone->second.c_str(), nullptr, 10);
        if (value >= 1000 && value <= 30000) config.deadzone = static_cast<int>(value);
    }
    return config;
}

const ActionKeys* pad_action(const std::string& name, PadContext context, const PadConfig& config, bool modifier) {
    for (std::size_t i = 0; i < kActionKeys.size(); ++i) {
        if (kActionKeys[i].pad == PadIn::Held && holds(config.buttons[i], name)) return nullptr;
    }
    for (std::size_t i = 0; i < kActionKeys.size(); ++i) {
        if (applies(kActionKeys[i].pad, context, modifier) && holds(config.buttons[i], name)) return &kActionKeys[i];
    }
    return nullptr;
}

bool PadState::modifier_held() const {
    for (std::size_t i = 0; i < kActionKeys.size(); ++i) {
        if (kActionKeys[i].pad != PadIn::Held) continue;
        if (std::any_of(config_.buttons[i].begin(), config_.buttons[i].end(), [&](const std::string& name) { return held_.count(name) != 0; })) return true;
    }
    return false;
}

void PadState::button(const std::string& name, bool down, PadContext context, std::vector<std::uint8_t>& codes) {
    if (!down) {
        const auto was = held_.find(name);
        if (was == held_.end()) return;
        if (was->second != 0) codes.push_back(was->second | kPadReleased);
        held_.erase(was);
        return;
    }
    if (held_.count(name) != 0) return;
    const ActionKeys* action = pad_action(name, context, config_, modifier_held());
    const std::uint8_t code = action != nullptr ? action->codes[0] : std::uint8_t{0};
    held_[name] = code;
    if (code != 0) codes.push_back(code);
}

void PadState::direction(Action which, From from, bool on, std::vector<std::uint8_t>& codes) {
    const auto at = static_cast<std::size_t>(which);
    if (at >= directions_.size()) return;
    std::array<bool, 2>& held = directions_[at];
    const bool was = held[0] || held[1];
    held[from == From::Dpad ? 0 : 1] = on;
    const bool now = held[0] || held[1];
    const std::uint8_t code = keys_of(which).codes[0];
    if (now != was) codes.push_back(now ? code : static_cast<std::uint8_t>(code | kPadReleased));
}

void PadState::stick(int x, int y, std::vector<std::uint8_t>& codes) {
    direction(Action::Left, From::Stick, x < -config_.deadzone, codes);
    direction(Action::Right, From::Stick, x > config_.deadzone, codes);
    direction(Action::Up, From::Stick, y < -config_.deadzone, codes);
    direction(Action::Down, From::Stick, y > config_.deadzone, codes);
}

}  // namespace presentation
