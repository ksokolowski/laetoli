// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include <string>

#include "doctest.h"
#include "presentation/input/pad_layout.hpp"
#include "presentation/input/pad_map.hpp"
#include "presentation/menu/menu_data.hpp"

using namespace presentation;

namespace {
BindingRows xbox() { return rows_of(kPadLayouts[0]); }
BindingRows nintendo() { return rows_of(kPadLayouts[1]); }
}  // namespace

TEST_CASE("pad layout: the settings read back as the layout they are, or as custom") {
    CHECK(pad_layout_of(xbox()) == "xbox");
    CHECK(pad_layout_of(nintendo()) == "nintendo");
    BindingRows rows = xbox();
    rows["pad_attack"] = {"y"};
    CHECK(pad_layout_of(rows) == kCustomPadLayout);
    CHECK(find_pad_layout("xbox") != nullptr);
    CHECK(find_pad_layout(kCustomPadLayout) == nullptr);
}

TEST_CASE("pad layout: the default settings are the xbox layout") {
    BindingRows rows;
    for (const char* key : kPadLayoutSettings) rows[key] = split_binding(setting_default(key));
    CHECK(pad_layout_of(rows) == "xbox");
}

TEST_CASE("pad layout: a button jump takes from attack changes places with it, and pick follows jump") {
    BindingRows rows = xbox();
    CHECK(pad_rebind(rows, "pad_jump", 0, "x"));
    CHECK(rows["pad_jump"] == BindingList{"x"});
    CHECK(rows["pad_attack"] == BindingList{"a"});
    CHECK(rows["pad_confirm"] == BindingList{"x"});
    CHECK(rows["pad_back"] == BindingList{"b"});
}

TEST_CASE("pad layout: jump moving onto back's button gives back the one it left") {
    BindingRows rows = xbox();
    CHECK(pad_rebind(rows, "pad_jump", 0, "b"));
    CHECK(rows["pad_jump"] == BindingList{"b"});
    CHECK(rows["pad_confirm"] == BindingList{"b"});
    CHECK(rows["pad_back"] == BindingList{"a"});
}

TEST_CASE("pad layout: back may share attack's button, as a menu's and play's are told apart") {
    BindingRows rows = xbox();
    CHECK(pad_rebind(rows, "pad_back", 0, "x"));
    CHECK(rows["pad_back"] == BindingList{"x"});
    CHECK(rows["pad_attack"] == BindingList{"x"});
    CHECK(rows["pad_jump"] == BindingList{"a"});
}

TEST_CASE("pad layout: back onto pick's button moves jump to where back was, and nintendo comes of it") {
    BindingRows rows = xbox();
    CHECK(pad_rebind(rows, "pad_attack", 0, "a"));  // attack and jump change places: jump x, attack a
    CHECK(pad_rebind(rows, "pad_jump", 0, "b"));    // jump to the right button; back takes the left
    CHECK(pad_rebind(rows, "pad_back", 0, "a"));
    CHECK(pad_layout_of(rows) == "nintendo");
}

TEST_CASE("pad layout: a second slot, and a pick that would leave an action with no button is refused") {
    BindingRows rows = xbox();
    CHECK(pad_rebind(rows, "pad_jump", 1, "y"));
    CHECK(rows["pad_jump"] == BindingList{"a", "y"});
    CHECK(rows["pad_confirm"] == BindingList{"a", "y"});
    const BindingRows before = rows;
    CHECK_FALSE(pad_rebind(rows, "pad_attack", 1, "start"));  // the menu's only button, with none to give it
    CHECK(rows == before);
    CHECK_FALSE(pad_rebind(rows, "pad_confirm", 0, "y"));
    CHECK_FALSE(pad_rebind(rows, "pad_deadzone", 0, "y"));
}

TEST_CASE("pad layout: every layout's buttons are a pad's, and its jump, attack and menu differ") {
    for (const PadLayout& layout : kPadLayouts) {
        for (const char* button : {layout.jump, layout.attack, layout.confirm, layout.back, layout.menu}) CHECK(is_pad_button(button));
        CHECK(std::string(layout.jump) != layout.attack);
        CHECK(std::string(layout.jump) != layout.menu);
        CHECK(std::string(layout.attack) != layout.menu);
        CHECK(std::string(layout.confirm) != layout.back);
        CHECK(std::string(layout.confirm) == layout.jump);
    }
}

TEST_CASE("pad layout: a button's name on a row is where it is") {
    CHECK(pad_button_label("a") == "Bottom");
    CHECK(pad_button_label("back") == "Select");
    CHECK(pad_button_label("something") == "something");
}

TEST_CASE("pad layout: the menu's rows are the ones a player rebinds") {
    int rows = 0;
    for (const MenuItem& item : built_in_menus().at(kScreenPad).items) {
        if (item.type != ItemType::Binding) continue;
        CHECK(std::find(kPadRebindable.begin(), kPadRebindable.end(), item.key) != kPadRebindable.end());
        ++rows;
    }
    CHECK(rows == static_cast<int>(kPadRebindable.size()));
}
