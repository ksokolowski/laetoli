// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "presentation/input/actions.hpp"

#include <algorithm>
#include <cstdio>

#include "presentation/input/action_map.hpp"
#include "presentation/menu/menu_keys.hpp"

namespace presentation {
namespace {

bool is_an_actions_code(std::uint8_t code) {
    return std::any_of(kActionKeys.begin(), kActionKeys.end(), [&](const ActionKeys& action) { return action.codes[0] == code || action.codes[1] == code; });
}

bool is_key_name(const std::string& name) { return SDL_GetScancodeFromName(name.c_str()) != SDL_SCANCODE_UNKNOWN; }

BindingList names_of(const ActionKeys& action, const std::map<std::string, std::string>& settings) {
    if (action.setting != nullptr) {
        const auto found = settings.find(action.setting);
        if (found != settings.end()) {
            BindingList names = valid_bindings(found->second, is_key_name);
            if (!names.empty()) return names;
            std::fprintf(stderr, "settings: no key named in %s (\"%s\"), so it stays as it was\n", action.setting, found->second.c_str());
        }
    }
    return split_binding(action.defaults);
}

}  // namespace

KeyBindings::KeyBindings(const std::map<std::string, std::string>& settings) {
    codes_.fill(kNoAction);
    for (const ActionKeys& action : kActionKeys) {
        const BindingList names = names_of(action, settings);
        for (std::size_t slot = 0; slot < names.size(); ++slot) {
            const SDL_Scancode key = SDL_GetScancodeFromName(names[slot].c_str());
            if (key != SDL_SCANCODE_UNKNOWN && codes_[key] == kNoAction) codes_[key] = action.codes[slot];
        }
    }
    // A key that's no action is still itself, as the original sees it: the title reads 1 and 2, and a code its digits, cs:99ca. Unless that's an action's code, or a key moved off one would still do it.
    for (const PlacedKey& placed : kPlacedKeys) {
        const SDL_Scancode key = SDL_GetScancodeFromName(placed.name);
        if (key != SDL_SCANCODE_UNKNOWN && codes_[key] == kNoAction && placed.code < kFirstCodeOfOurs && !is_an_actions_code(placed.code)) codes_[key] = placed.code;
    }
}

std::uint8_t KeyBindings::code_of(SDL_Scancode key) const { return codes_[key]; }

}  // namespace presentation
