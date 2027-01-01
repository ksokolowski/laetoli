// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "presentation/menu/menu.hpp"

#include <algorithm>
#include <cstdlib>

#include "presentation/input/binding_slots.hpp"

namespace presentation {
namespace {

bool selectable(const MenuItem& item) { return item.type != ItemType::Readout; }

constexpr std::size_t kTextShown = 20;  // of a text's first line

}  // namespace

void Menu::enter(const std::string& screen) {
    const auto found = model_.find(screen);
    if (found == model_.end() || found->second.items.empty()) return;
    stack_.emplace_back(screen, 0);
    column_ = 0;
    capture_passes_ = 0;
    const auto& items = found->second.items;
    const auto first = std::find_if(items.begin(), items.end(), selectable);
    stack_.back().second = first != items.end() ? static_cast<int>(first - items.begin()) : 0;
}

void Menu::open(const std::string& screen) {
    stack_.clear();
    enter(screen);
}

const std::string& Menu::current_screen() const {
    static const std::string kNone;
    return stack_.empty() ? kNone : stack_.back().first;
}

const MenuScreen& Menu::screen() const {
    static const MenuScreen kEmpty;
    const auto found = model_.find(current_screen());
    return found != model_.end() ? found->second : kEmpty;
}

const MenuItem* Menu::selected_item() const { return is_open() ? &selected() : nullptr; }

std::string Menu::slot_text(const MenuItem& item, std::size_t slot) const {
    if (capturing() && &item == &selected() && column_ == slot) return item.key.rfind("pad_", 0) == 0 ? "Press one" : "Press a key";
    const BindingList names = split_binding(values_.get(item.key));
    return slot < names.size() ? values_.binding_label(item.key, names[slot]) : "---";
}

std::optional<std::string> Menu::value_of(const MenuItem& item) const {
    switch (item.type) {
        case ItemType::Toggle: return values_.get(item.key) == "1" ? "On" : "Off";  // as the choices' values are written: the game's font has one case
        case ItemType::Slider: return values_.get(item.key);
        case ItemType::Choice:
        case ItemType::Action: {
            if (item.key.empty()) return std::nullopt;
            const std::string now = values_.get(item.key);
            const auto at = std::find(item.values.begin(), item.values.end(), now);
            const auto i = static_cast<std::size_t>(at - item.values.begin());
            return at != item.values.end() && i < item.value_labels.size() ? item.value_labels[i] : now;
        }
        case ItemType::Readout: return item.key.empty() ? std::nullopt : std::optional<std::string>(values_.get(item.key));
        case ItemType::Text: {
            const std::string now = values_.get(item.key);
            const std::string first = now.substr(0, now.find('\n'));
            if (now.empty()) return std::string("---");
            if (first.size() > kTextShown) return first.substr(0, kTextShown - 3) + "...";
            return first.size() < now.size() ? first + "..." : first;
        }
        default: return std::nullopt;
    }
}

std::vector<MenuRow> Menu::rows() const {
    std::vector<MenuRow> out;
    for (const MenuItem& item : screen().items) {
        MenuRow row{item.label, value_of(item), selectable(item), std::nullopt, -1};
        if (item.type == ItemType::Binding) {
            row.value = slot_text(item, 0);
            row.value2 = slot_text(item, 1);
            if (&item == &selected()) row.column = static_cast<int>(column_);
        }
        out.push_back(std::move(row));
    }
    return out;
}

void Menu::move(int by) {
    if (!is_open() || by == 0) return;
    capture_passes_ = 0;
    const auto& items = screen().items;
    const int count = static_cast<int>(items.size());
    int at = cursor();
    for (int i = 0; i < count; ++i) {
        at = (at + (by > 0 ? 1 : -1) + count) % count;
        if (selectable(items[static_cast<std::size_t>(at)])) {
            stack_.back().second = at;
            column_ = 0;
            return;
        }
    }
}

// A value the row doesn't list still has a place to move on from, so it isn't taken for the first listed.
void Menu::cycle(const MenuItem& item, int by) {
    std::vector<std::string> values = item.values;
    if (values.empty()) return;
    const std::string now = values_.get(item.key);
    if (std::find(values.begin(), values.end(), now) == values.end()) values.insert(values.begin(), now);
    const int count = static_cast<int>(values.size());
    const int at = static_cast<int>(std::find(values.begin(), values.end(), now) - values.begin());
    values_.set(item.key, values[static_cast<std::size_t>((at + (by > 0 ? 1 : -1) + count) % count)]);
}

void Menu::adjust(int by) {
    if (!is_open() || by == 0 || capturing()) return;
    const MenuItem& item = selected();
    switch (item.type) {
        case ItemType::Binding:  // the second slot only once there's a first to go with it
            column_ = by > 0 && !split_binding(values_.get(item.key)).empty() ? 1 : 0;
            break;
        case ItemType::Toggle: values_.set(item.key, values_.get(item.key) == "1" ? "0" : "1"); break;
        case ItemType::Choice: cycle(item, by); break;
        case ItemType::Action:
            if (!item.key.empty()) cycle(item, by);
            break;
        case ItemType::Slider: {
            const long now = std::strtol(values_.get(item.key).c_str(), nullptr, 10);
            values_.set(item.key, std::to_string(std::clamp<long>(now + (by > 0 ? item.step : -item.step), item.min, item.max)));
            break;
        }
        default: break;
    }
}

std::string Menu::activate() {
    if (!is_open() || capturing()) return {};
    const MenuItem& item = selected();
    switch (item.type) {
        case ItemType::Submenu: enter(item.target); return {};
        case ItemType::Back: back(); return {};
        case ItemType::Toggle:
        case ItemType::Choice: adjust(1); return {};
        case ItemType::Binding: capture_passes_ = kCapturePasses; return {};
        case ItemType::Action:
        case ItemType::Text: return item.target;
        default: return {};
    }
}

void Menu::back() {
    if (!is_open()) return;
    capture_passes_ = 0;
    column_ = 0;
    stack_.pop_back();
}

void Menu::finish_capture(const std::string& name) {
    if (!capturing()) return;
    capture_passes_ = 0;
    values_.set_binding(selected().key, column_, name);
}

void Menu::tick() {
    if (capture_passes_ > 0) --capture_passes_;
}

void Menu::clear_second_slot() {
    if (!is_open() || selected().type != ItemType::Binding) return;
    const BindingList names = split_binding(values_.get(selected().key));
    if (names.size() > 1) values_.set(selected().key, names[0]);
    column_ = 0;
}

}  // namespace presentation
