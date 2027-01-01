// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <algorithm>
#include <array>
#include <string>

#include "presentation/menu/rebind.hpp"

namespace presentation {

// The pad's face buttons as one choice, after Olduvai's: a layout is a view of the pad_* settings, not a setting of its own. Picking
// one writes them, and what's in them reads back as the layout it is, or as custom. Buttons are SDL's names, by position. Pure.
struct PadLayout {
    const char* id;
    const char* jump;
    const char* attack;
    const char* confirm;
    const char* back;
    const char* menu;
};

// Xbox is the default. Nintendo has jump and pick on the right button, where such a pad prints A, and attack and back on the bottom
// one, its B: back is a menu's and attack isn't, so they share it as a console's B does.
inline constexpr std::array<PadLayout, 2> kPadLayouts{{
    {"xbox", "a", "x", "a", "b", "start"},
    {"nintendo", "b", "a", "b", "a", "start"},
}};
inline constexpr const char* kCustomPadLayout = "custom";
inline constexpr const char* kPadLayoutKey = "pad_layout";
inline constexpr std::array<const char*, 5> kPadLayoutSettings{"pad_jump", "pad_attack", "pad_confirm", "pad_back", "pad_menu"};
// What a player gives a button to, in the menu. Pick follows jump.
inline constexpr std::array<const char*, 4> kPadRebindable{"pad_jump", "pad_attack", "pad_menu", "pad_back"};

inline BindingRows rows_of(const PadLayout& layout) {
    return {{"pad_jump", {layout.jump}}, {"pad_attack", {layout.attack}}, {"pad_confirm", {layout.confirm}}, {"pad_back", {layout.back}}, {"pad_menu", {layout.menu}}};
}

inline const PadLayout* find_pad_layout(const std::string& id) {
    for (const PadLayout& layout : kPadLayouts) {
        if (id == layout.id) return &layout;
    }
    return nullptr;
}

// The layout these are, or custom. `rows` holds the five settings.
inline std::string pad_layout_of(const BindingRows& rows) {
    for (const PadLayout& layout : kPadLayouts) {
        const BindingRows its = rows_of(layout);
        if (std::all_of(its.begin(), its.end(), [&](const auto& row) { const auto found = rows.find(row.first); return found != rows.end() && found->second == row.second; })) return layout.id;
    }
    return kCustomPadLayout;
}

namespace pad_layout_detail {

inline bool holds(const BindingList& names, const std::string& name) { return std::find(names.begin(), names.end(), name) != names.end(); }

// After jump moved: a back button jump now holds takes the one jump gave up, or goes if there's none. False if back is left empty.
inline bool back_off_jump(BindingList& back, const BindingList& jump_before, const BindingList& jump) {
    std::string given_up;
    for (const std::string& name : jump_before) {
        if (!holds(jump, name)) given_up = name;
    }
    for (auto it = back.begin(); it != back.end();) {
        if (!holds(jump, *it)) {
            ++it;
        } else if (!given_up.empty() && !holds(back, given_up)) {
            *it++ = given_up;
        } else {
            it = back.erase(it);
        }
    }
    return !back.empty();
}

}  // namespace pad_layout_detail

// A slot of one of kPadRebindable takes a button. Jump, attack and the menu's are told apart in play, so a button one of them holds
// changes places with this slot's; back is a menu's, so it may share a button with attack, but not with pick, which is jump's.
// False, with nothing changed, for any other key, or if it would leave an action with no button.
inline bool pad_rebind(BindingRows& rows, const std::string& key, std::size_t slot, const std::string& name) {
    using pad_layout_detail::holds;
    BindingRows play{{"pad_jump", rows["pad_jump"]}, {"pad_attack", rows["pad_attack"]}, {"pad_menu", rows["pad_menu"]}};
    BindingList back = rows["pad_back"];
    const BindingList jump_before = play["pad_jump"];
    if (key == "pad_back") {
        BindingList& jump = play["pad_jump"];
        const auto held = std::find(jump.begin(), jump.end(), name);
        if (held != jump.end()) {  // onto pick's button: that slot of jump takes back's old one, by play's rules
            if (slot >= back.size() || !rebind(play, "pad_jump", static_cast<std::size_t>(held - jump.begin()), back[slot])) return false;
        }
        BindingRows alone{{"pad_back", back}};
        if (!rebind(alone, "pad_back", slot, name)) return false;
        back = alone["pad_back"];
    } else {
        if (play.count(key) == 0 || !rebind(play, key, slot, name)) return false;
        if (!pad_layout_detail::back_off_jump(back, jump_before, play["pad_jump"])) return false;
    }
    for (const auto& [play_key, names] : play) {
        if (names.empty()) return false;
        rows[play_key] = names;
    }
    rows["pad_back"] = back;
    rows["pad_confirm"] = play["pad_jump"];
    return true;
}

// What a row shows for a button: by where it is, as pads print different letters.
inline std::string pad_button_label(const std::string& button) {
    constexpr std::array<std::array<const char*, 2>, 12> kLabels{{{"a", "Bottom"}, {"b", "Right"}, {"x", "Left"}, {"y", "Top"}, {"leftshoulder", "L1"}, {"rightshoulder", "R1"}, {"lefttrigger", "L2"}, {"righttrigger", "R2"},
                                                                  {"back", "Select"}, {"start", "Start"}, {"leftstick", "L3"}, {"rightstick", "R3"}}};
    for (const auto& label : kLabels) {
        if (button == label[0]) return label[1];
    }
    return button;
}

}  // namespace presentation
