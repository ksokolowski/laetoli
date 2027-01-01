// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include <doctest.h>

#include <map>
#include <string>

#include "presentation/menu/menu.hpp"
#include "presentation/menu/menu_data.hpp"
#include "presentation/menu/menu_keys.hpp"
#include "presentation/menu/rebind.hpp"
#include "presentation/menu/settings_stage.hpp"

using namespace presentation;

namespace {
constexpr int kSpawnRows = 14;  // systems::kCheatPickups, which this test doesn't link
}

namespace {

class Values : public MenuValues {
public:
    std::map<std::string, std::string> held;
    std::string get(const std::string& key) override { return held[key]; }
    void set(const std::string& key, const std::string& value) override { held[key] = value; }
    bool set_binding(const std::string& key, std::size_t slot, const std::string& name) override {
        held[key] = std::to_string(slot) + name;
        return true;
    }
};

MenuItem row(ItemType type, const char* label, const char* key = "") {
    MenuItem item;
    item.type = type;
    item.label = label;
    item.key = key;
    return item;
}

MenuModel test_model() {
    MenuItem choice = row(ItemType::Choice, "Card", "card");
    choice.values = {"sb", "off"};
    choice.value_labels = {"Sound Blaster", "Off"};
    MenuItem slider = row(ItemType::Slider, "Volume", "volume");
    slider.min = 0;
    slider.max = 100;
    slider.step = 5;
    MenuItem sub = row(ItemType::Submenu, "More");
    sub.target = "more";
    MenuItem dangling = row(ItemType::Submenu, "Nowhere");
    dangling.target = "nowhere";
    MenuItem act = row(ItemType::Action, "Go");
    act.target = "go";
    MenuModel m;
    m["main"] = {"Main", {row(ItemType::Readout, "Read me"), choice, slider, row(ItemType::Toggle, "God", "god"), sub, dangling, act, row(ItemType::Back, "Back")}};
    m["more"] = {"More", {row(ItemType::Binding, "Left", "key_left"), row(ItemType::Back, "Back")}};
    m["empty"] = {"Empty", {}};
    return m;
}

}  // namespace

TEST_CASE("menu: a screen that isn't there, or has no rows, doesn't open") {
    const MenuModel model = test_model();
    Values values;
    Menu menu(model, values);
    menu.open("nowhere");
    CHECK_FALSE(menu.is_open());
    menu.open("empty");
    CHECK_FALSE(menu.is_open());
}

TEST_CASE("menu: the cursor skips a readout and wraps") {
    const MenuModel model = test_model();
    Values values;
    Menu menu(model, values);
    menu.open("main");
    CHECK(menu.cursor() == 1);
    menu.move(-1);
    CHECK(menu.cursor() == 7);
    menu.move(1);
    CHECK(menu.cursor() == 1);
}

TEST_CASE("menu: a choice cycles both ways, and moves on from a value it doesn't list") {
    const MenuModel model = test_model();
    Values values;
    values.held["card"] = "gus";
    Menu menu(model, values);
    menu.open("main");
    CHECK(menu.rows()[1].value == "gus");
    menu.adjust(1);
    CHECK(values.held["card"] == "sb");
    CHECK(menu.rows()[1].value == "Sound Blaster");
    menu.adjust(-1);
    CHECK(values.held["card"] == "off");
    values.held["card"] = "gus";
    menu.adjust(-1);
    CHECK(values.held["card"] == "off");
}

TEST_CASE("menu: a slider stops at its ends, and a bad value counts as its bottom") {
    const MenuModel model = test_model();
    Values values;
    values.held["volume"] = "98";
    Menu menu(model, values);
    menu.open("main");
    menu.move(1);
    menu.adjust(1);
    CHECK(values.held["volume"] == "100");
    values.held["volume"] = "not a number";
    menu.adjust(-1);
    CHECK(values.held["volume"] == "0");
}

TEST_CASE("menu: a submenu goes in, back comes out, and back from the first closes") {
    const MenuModel model = test_model();
    Values values;
    Menu menu(model, values);
    menu.open("main");
    menu.move(1);
    menu.move(1);
    menu.move(1);
    CHECK(menu.selected_item()->label == "More");
    menu.activate();
    CHECK(menu.current_screen() == "more");
    menu.back();
    CHECK(menu.current_screen() == "main");
    CHECK(menu.cursor() == 4);
    menu.back();
    CHECK_FALSE(menu.is_open());
}

TEST_CASE("menu: a submenu to nowhere stays put, and an action gives its name") {
    const MenuModel model = test_model();
    Values values;
    Menu menu(model, values);
    menu.open("main");
    for (int i = 0; i < 4; ++i) menu.move(1);
    menu.activate();
    CHECK(menu.current_screen() == "main");
    menu.move(1);
    CHECK(menu.activate() == "go");
}

TEST_CASE("menu: a capture ends on a key or when its passes run out") {
    const MenuModel model = test_model();
    Values values;
    values.held["key_left"] = "Left,L";
    Menu menu(model, values);
    menu.open("more");
    menu.adjust(1);
    CHECK(menu.rows()[0].column == 1);
    menu.activate();
    CHECK(menu.capturing());
    CHECK(menu.rows()[0].value2 == "Press a key");
    menu.finish_capture("J");
    CHECK_FALSE(menu.capturing());
    CHECK(values.held["key_left"] == "1J");
    menu.activate();
    for (int i = 0; i < Menu::kCapturePasses; ++i) menu.tick();
    CHECK_FALSE(menu.capturing());
    menu.clear_second_slot();
    CHECK(values.held["key_left"] == "1J");
}

TEST_CASE("menu: the second slot empties, and with none there's nothing to do") {
    const MenuModel model = test_model();
    Values values;
    values.held["key_left"] = "Left,L";
    Menu menu(model, values);
    menu.open("more");
    menu.clear_second_slot();
    CHECK(values.held["key_left"] == "Left");
    menu.clear_second_slot();
    CHECK(values.held["key_left"] == "Left");
}

TEST_CASE("the built-in menus: every submenu's screen is there, and asks start on No") {
    const MenuModel& menus = built_in_menus();
    for (const auto& [unused, screen] : menus) {
        (void)unused;
        CHECK_FALSE(screen.items.empty());
        for (const MenuItem& item : screen.items) {
            if (item.type == ItemType::Submenu) CHECK(menus.count(item.target) == 1);
        }
    }
    CHECK(menus.at("ask_exit").items.front().label == "No");
    CHECK(menus.at("ask_title").items.front().label == "No");
}

TEST_CASE("placed keys: names and codes go both ways, each once") {
    for (const PlacedKey& key : kPlacedKeys) {
        CHECK(placed_code(key.name) == key.code);
        CHECK(std::string(placed_name(key.code)) == key.name);
    }
    CHECK(placed_code("nothing") == 0);
    CHECK(placed_name(0xff) == nullptr);
}

TEST_CASE("the stage: the net change for each key, and one put back drops out") {
    SettingsStage stage;
    stage.stage("volume", "Volume", "100", "95");
    stage.stage("volume", "Volume", "95", "90");
    REQUIRE(stage.changes().size() == 1);
    CHECK(stage.changes()[0].old_value == "100");
    CHECK(stage.changes()[0].new_value == "90");
    CHECK(*stage.value("volume") == "90");
    stage.stage("volume", "Volume", "90", "100");
    CHECK(stage.empty());
    CHECK(stage.value("volume") == nullptr);
    stage.stage("same", "Same", "1", "1");
    CHECK(stage.empty());
}

TEST_CASE("the menus: Options reaches sound, and not the way out") {
    const auto under = screens_under(built_in_menus(), kScreenOptions);
    CHECK(under.count("sound") == 1);
    CHECK(under.count(kScreenPause) == 0);
    CHECK(under.count(kScreenConfirm) == 0);
}

TEST_CASE("rebinding: a key another row holds swaps with what this slot had") {
    BindingRows rows{{"left", {"Left", "L"}}, {"right", {"Right", ";"}}};
    CHECK(rebind(rows, "left", 0, "Right"));
    CHECK(rows["left"] == BindingList{"Right", "L"});
    CHECK(rows["right"] == BindingList{"Left", ";"});
}

TEST_CASE("rebinding: within a row, the two slots change places") {
    BindingRows rows{{"left", {"Left", "L"}}};
    CHECK(rebind(rows, "left", 0, "L"));
    CHECK(rows["left"] == BindingList{"L", "Left"});
}

TEST_CASE("rebinding: the key it already has changes nothing") {
    BindingRows rows{{"left", {"Left", "L"}}};
    CHECK(rebind(rows, "left", 1, "L"));
    CHECK(rows["left"] == BindingList{"Left", "L"});
}

TEST_CASE("rebinding: an empty second slot takes a key from another row with one to spare") {
    BindingRows rows{{"left", {"Left"}}, {"right", {"Right", ";"}}};
    CHECK(rebind(rows, "left", 1, ";"));
    CHECK(rows["left"] == BindingList{"Left", ";"});
    CHECK(rows["right"] == BindingList{"Right"});
}

TEST_CASE("rebinding: it won't leave an action with no key") {
    BindingRows rows{{"left", {"Left"}}, {"right", {"Right"}}};
    CHECK_FALSE(rebind(rows, "left", 1, "Right"));
    CHECK(rows["left"] == BindingList{"Left"});
    CHECK(rows["right"] == BindingList{"Right"});
}

TEST_CASE("rebinding: a key nothing holds just goes in, and past the slots is refused") {
    BindingRows rows{{"left", {"Left", "L"}}};
    CHECK(rebind(rows, "left", 0, "J"));
    CHECK(rows["left"] == BindingList{"J", "L"});
    CHECK_FALSE(rebind(rows, "left", 2, "K"));
}

TEST_CASE("the key rows: each has the default of a real action") {
    for (const MenuItem& row : built_in_menus().at(kScreenKeys).items) {
        if (row.type == ItemType::Binding) CHECK_FALSE(setting_default(row.key).empty());
    }
}

TEST_CASE("the video's spawn row: the game's view unless asked for, and marked as changing play") {
    CHECK(setting_default("spawn_view") == "game");
    const MenuItem* row = nullptr;
    for (const MenuItem& item : built_in_menus().at("video").items) {
        if (item.key == "spawn_view") row = &item;
    }
    REQUIRE(row != nullptr);
    CHECK(row->type == ItemType::Choice);
    CHECK(row->values == std::vector<std::string>{"game", "picture"});
    REQUIRE(row->value_labels.size() == 2);
    CHECK(row->value_labels[1].find("changes play") != std::string::npos);
}

TEST_CASE("the give list: six rows, each a place in the frames it names") {
    int rows = 0;
    for (const MenuItem& row : built_in_menus().at("give").items) {
        if (row.type != ItemType::Action) continue;
        ++rows;
        CHECK(std::stoi(row.target.substr(std::string(kActionSpawnPrefix).size())) < kSpawnRows);
    }
    CHECK(rows == 6);
}
