// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <algorithm>
#include <map>
#include <string>

#include "presentation/input/binding_slots.hpp"

namespace presentation {

using BindingRows = std::map<std::string, BindingList>;

// A row's slot takes a key. If another slot holds it, the two change places, so a key never does two things and none is lost.
// False, with nothing changed, if that would leave an action with no key: the other row's only key, with none here to give it.
inline bool rebind(BindingRows& rows, const std::string& key, std::size_t slot, const std::string& name) {
    BindingList& mine = rows[key];
    if (slot > mine.size() || slot >= kBindingSlots) return false;
    const bool had = slot < mine.size();
    const std::string given = had ? mine[slot] : std::string();
    if (had && given == name) return true;
    for (auto& [other_key, other] : rows) {
        const auto held = std::find(other.begin(), other.end(), name);
        if (held == other.end()) continue;
        if (had) {
            *held = given;
        } else if (other.size() > 1) {
            other.erase(held);
        } else {
            return false;
        }
        (void)other_key;
        break;
    }
    if (had) {
        mine[slot] = name;
    } else {
        mine.push_back(name);
    }
    return true;
}

}  // namespace presentation
