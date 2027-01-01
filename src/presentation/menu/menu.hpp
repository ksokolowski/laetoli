// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace presentation {

// A menu, on Olduvai's model: pure, driven by a table of screens, with its values held as strings elsewhere.
enum class ItemType { Submenu, Action, Toggle, Choice, Slider, Back, Readout, Binding, Text };

struct MenuItem {
    ItemType type = ItemType::Readout;
    std::string label;
    std::string target;  // a submenu's screen, or an action's name
    std::string key;     // the value it shows and changes
    std::vector<std::string> values;  // a choice's, as stored
    std::vector<std::string> value_labels;  // and as shown, if they differ
    int min = 0, max = 0, step = 0;  // a slider's
};

struct MenuScreen {
    std::string header;
    std::vector<MenuItem> items;
};

using MenuModel = std::map<std::string, MenuScreen>;

// Where a menu's values live. Toggles hold "0" or "1", sliders a number, and a binding row up to two names, "Left,L".
class MenuValues {
public:
    MenuValues() = default;
    MenuValues(const MenuValues&) = delete;
    MenuValues& operator=(const MenuValues&) = delete;
    virtual ~MenuValues() = default;
    virtual std::string get(const std::string& key) = 0;
    virtual void set(const std::string& key, const std::string& value) = 0;
    // A row's slot takes a key's name, by the rules of what holds it. False if it's refused.
    virtual bool set_binding(const std::string& key, std::size_t slot, const std::string& name) = 0;
    // What a binding row shows for a name it holds. A key's is its name.
    virtual std::string binding_label(const std::string& /*key*/, const std::string& name) { return name; }
};

struct MenuRow {
    std::string label;
    std::optional<std::string> value;
    bool selectable = true;
    std::optional<std::string> value2;  // a binding row's second slot
    int column = -1;  // the slot that's selected, on the selected binding row
};

class Menu {
public:
    Menu(const MenuModel& model, MenuValues& values) : model_(model), values_(values) {}

    // An unknown or empty screen doesn't open.
    void open(const std::string& screen);
    // Further in, as a submenu goes.
    void enter(const std::string& screen);
    void close() { stack_.clear(); }
    bool is_open() const { return !stack_.empty(); }
    const std::string& current_screen() const;
    int cursor() const { return stack_.empty() ? 0 : stack_.back().second; }
    const std::string& header() const { return screen().header; }
    std::vector<MenuRow> rows() const;
    const MenuItem* selected_item() const;

    void move(int by);
    void adjust(int by);
    // Enter. An action's name, if it was one.
    std::string activate();
    void back();

    // Enter on a binding row makes its slot listen. It stops on a key, or after kCapturePasses, counted so a walk's the same each time.
    bool capturing() const { return capture_passes_ > 0; }
    void finish_capture(const std::string& name);
    void cancel_capture() { capture_passes_ = 0; }
    std::size_t column() const { return column_; }
    void tick();  // a pass of the menu's loop
    // Empties the selected binding row's second slot.
    void clear_second_slot();

    static constexpr int kCapturePasses = 350;  // 5 s of passes

private:
    const MenuScreen& screen() const;
    const MenuItem& selected() const { return screen().items[static_cast<std::size_t>(cursor())]; }
    std::optional<std::string> value_of(const MenuItem& item) const;
    std::string slot_text(const MenuItem& item, std::size_t slot) const;
    void cycle(const MenuItem& item, int by);

    const MenuModel& model_;
    MenuValues& values_;
    std::vector<std::pair<std::string, int>> stack_;  // screen and cursor
    std::size_t column_ = 0;
    int capture_passes_ = 0;
};

}  // namespace presentation
