// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "app/game_menu.hpp"
#include "presentation/input/pad_layout.hpp"
#include "presentation/input/pad_map.hpp"

#include <algorithm>
#include <cstdlib>
#include <utility>

#include "app/about.hpp"
#include "presentation/picture.hpp"
#include "presentation/menu/menu_data.hpp"
#include "presentation/menu/menu_keys.hpp"
#include "presentation/menu/rebind.hpp"

namespace app {

namespace {

// A value as its row shows it.
std::string shown(const presentation::MenuItem* item, const std::string& value) {
    if (item == nullptr) return value;
    const auto at = std::find(item->values.begin(), item->values.end(), value);
    const auto i = static_cast<std::size_t>(at - item->values.begin());
    return at != item->values.end() && i < item->value_labels.size() ? item->value_labels[i] : value;
}

const presentation::MenuItem* row_of(const std::string& key) {
    for (const auto& [unused, screen] : presentation::built_in_menus()) {
        (void)unused;
        for (const presentation::MenuItem& item : screen.items) {
            if (item.key == key) return &item;
        }
    }
    return nullptr;
}

}  // namespace

GameMenu::GameMenu(Hooks hooks)
    : hooks_(std::move(hooks)), settings_(load_settings()), options_(presentation::screens_under(presentation::built_in_menus(), presentation::kScreenOptions)), menu_(presentation::built_in_menus(), *this) {}

void GameMenu::open(MenuPlace place, MenuOpening opening, bool cheats, const core::Cheats& now) {
    using namespace presentation;
    asked_ = MenuAsked::Nothing;
    editor_.reset();
    for_this_run_[kRowGod] = std::to_string(static_cast<int>(now.god));
    for_this_run_[kRowLives] = now.endless_lives ? "1" : "0";
    if (opening == MenuOpening::Report) {
        menu_.open(kScreenReport);
        return;
    }
    switch (place) {
        case MenuPlace::Title: menu_.open(kScreenTitle); break;
        case MenuPlace::Level: menu_.open(opening == MenuOpening::Cheats ? kScreenCheats : cheats ? kScreenPauseCheats : kScreenPause); break;
        case MenuPlace::OnlyExit: menu_.open(kScreenOnlyExit); break;
    }
}

void GameMenu::key(std::uint8_t code) { key(code, true); }

void GameMenu::key(std::uint8_t code, bool pressed) {
    using namespace presentation;
    if (editor_) {
        edit_key(code, pressed);
        return;
    }
    if (!pressed) return;
    if (menu_.capturing()) {
        capture_key(code);
        return;
    }
    if (code == kPlacedEscape && menu_.current_screen() == kScreenConfirm) {  // not yet: back to the options, with the changes still staged
        menu_.back();
        menu_.enter(kScreenOptions);
        was_in_options_ = true;
        return;
    }
    switch (code) {
        case kPlacedUp: menu_.move(-1); break;
        case kPlacedDown: menu_.move(1); break;
        case kPlacedLeft: menu_.adjust(-1); break;
        case kPlacedRight: menu_.adjust(1); break;
        case kPlacedReturn:
        case kPlacedSpace: run_action(menu_.activate()); break;
        case kPlacedEscape: menu_.back(); break;
        case kPlacedBackspace:
        case kPlacedDelete: menu_.clear_second_slot(); break;
        default: break;
    }
    follow_options();
}

void GameMenu::edit_key(std::uint8_t code, bool pressed) {
    if (!editor_) return;
    const presentation::EditorEnd end = editor_->key(code, pressed);
    if (end != presentation::EditorEnd::None) close_editor(end == presentation::EditorEnd::Save);
}

void GameMenu::type(const std::string& typed) {
    if (editor_) editor_->type(typed);
}

void GameMenu::close_editor(bool save) {
    if (!editor_) return;
    if (save) for_this_run_[presentation::kReportNotes] = editor_->editor().text();
    editor_.reset();
    if (hooks_.typing) hooks_.typing(false);
}

void GameMenu::write_report() {
    using namespace presentation;
    const std::string where = hooks_.report ? hooks_.report({get(kReportTag), get(kReportRepeats), for_this_run_[kReportNotes]}) : std::string();
    report_where_ = where.empty() ? "Nowhere: it couldn't be written" : where;  // the menu shows a long one's end
    for_this_run_.erase(kReportNotes);
    menu_.open(kScreenReportDone);
}

// Esc gives up, and either delete empties a second slot.
void GameMenu::capture_key(std::uint8_t code) {
    using namespace presentation;
    if (code == kPlacedEscape) {
        menu_.cancel_capture();
    } else if ((code == kPlacedBackspace || code == kPlacedDelete) && menu_.column() == 1) {
        menu_.cancel_capture();
        menu_.clear_second_slot();
    } else if (const char* name = placed_name(code)) {
        menu_.finish_capture(name);
    }
}

bool GameMenu::wants_pad_button() const {
    const presentation::MenuItem* row = menu_.selected_item();
    return menu_.capturing() && row != nullptr && row->key.rfind("pad_", 0) == 0;
}

// The modifier isn't a row's to take: held, it makes the others the shortcuts'.
void GameMenu::pad_button(const std::string& name) {
    if (!wants_pad_button()) return;
    const presentation::BindingList modifier = presentation::split_binding(get("pad_modifier"));
    if (std::find(modifier.begin(), modifier.end(), name) != modifier.end()) return;
    menu_.finish_capture(name);
}

presentation::BindingRows GameMenu::pad_rows() {
    presentation::BindingRows rows;
    for (const char* key : presentation::kPadLayoutSettings) rows[key] = presentation::split_binding(get(key));
    return rows;
}

void GameMenu::reset_pad() {
    for (const char* key : presentation::kPadLayoutSettings) set(key, default_of(key));  // a handheld's are its own
}

std::string GameMenu::binding_label(const std::string& key, const std::string& name) { return key.rfind("pad_", 0) == 0 ? presentation::pad_button_label(name) : name; }

void GameMenu::reset_keys() {
    using namespace presentation;
    for (const MenuItem& row : built_in_menus().at(kScreenKeys).items) {
        if (row.type == ItemType::Binding) set(row.key, setting_default(row.key));
    }
}

// Leaving Options with something staged asks what to do with it.
void GameMenu::follow_options() {
    const bool in_options = options_.count(menu_.current_screen()) != 0;
    if (was_in_options_ && !in_options && !stage_.empty() && menu_.is_open()) menu_.enter(presentation::kScreenConfirm);
    was_in_options_ = in_options;
}

void GameMenu::apply() {
    for (const presentation::SettingsStage::Change& change : stage_.changes()) settings_[change.key] = change.new_value;
    stage_.clear();
    menu_.back();
    if (hooks_.applied) hooks_.applied(settings_);
    if (!save_settings(settings_)) menu_.enter(presentation::kScreenSaveFailed);
}

void GameMenu::discard() {
    for (const presentation::SettingsStage::Change& change : stage_.changes()) {
        if (hooks_.preview) hooks_.preview(change.key, change.old_value);
    }
    stage_.clear();
    menu_.back();
}

int GameMenu::start_level() { return static_cast<int>(std::strtol(get(presentation::kStartLevel).c_str(), nullptr, 10)); }

bool GameMenu::start_expert() { return get(presentation::kStartDifficulty) == "expert"; }

int GameMenu::warp_level() { return static_cast<int>(std::strtol(get(presentation::kWarpLevel).c_str(), nullptr, 10)); }

int GameMenu::god() { return static_cast<int>(std::strtol(get(presentation::kRowGod).c_str(), nullptr, 10)); }

bool GameMenu::endless_lives() { return get(presentation::kRowLives) == "1"; }

bool GameMenu::show_secrets() { return get(presentation::kRowSecrets) == "1"; }

bool GameMenu::show_warps() { return get(presentation::kRowWarps) == "1"; }

std::string GameMenu::change_text(std::size_t at) const {
    constexpr std::size_t kFits = 35;  // the game's font's letters in a line of the widest slab
    if (at >= stage_.changes().size()) return {};
    const presentation::SettingsStage::Change& change = stage_.changes()[at];
    const presentation::MenuItem* row = row_of(change.key);
    const std::string to = shown(row, change.new_value);
    const std::string whole = change.label + ": " + shown(row, change.old_value) + " > " + to;
    return whole.size() <= kFits ? whole : change.label + ": " + to;
}

void GameMenu::ask(MenuAsked what) {
    asked_ = what;
    menu_.close();
}

void GameMenu::run_action(const std::string& action) {
    using namespace presentation;
    if (action == kActionResume) menu_.close();
    if (action == kActionEditNotes) {
        editor_.emplace("Bug report notes", for_this_run_[kReportNotes]);
        if (hooks_.typing) hooks_.typing(true);
    }
    if (action == kActionWriteReport) write_report();
    if (action == kActionApply) apply();
    if (action == kActionDiscard) discard();
    if (action == kActionResetKeys) reset_keys();
    if (action == kActionResetPad) reset_pad();
    if (action == kActionRestart) ask(MenuAsked::Restart);
    if (action == kActionStart) ask(MenuAsked::Start);
    if (action == kActionSave) ask(MenuAsked::Save);
    if (action == kActionLoad) ask(MenuAsked::Load);
    if (action == kActionToTitle) ask(MenuAsked::ToTitle);
    if (action == kActionExit) ask(MenuAsked::Exit);
    if (action == kActionRefill) ask(MenuAsked::Refill);
    if (action == kActionBeatBoss) ask(MenuAsked::BeatBoss);
    if (action == kActionWarp) ask(MenuAsked::Warp);
    if (action == kActionLights) ask(MenuAsked::Lights);
    if (action == kActionFinish) ask(MenuAsked::Finish);
    if (action.rfind(kActionSpawnPrefix, 0) == 0) {
        spawn_place_ = static_cast<int>(std::strtol(action.c_str() + std::char_traits<char>::length(kActionSpawnPrefix), nullptr, 10));
        ask(MenuAsked::Spawn);
    }
}

// The readouts that aren't settings: empty optional for what is one.
std::optional<std::string> GameMenu::shown_only(const std::string& key) const {
    using namespace presentation;
    const auto after = [&](const char* prefix) { return std::strtoul(key.c_str() + std::char_traits<char>::length(prefix), nullptr, 10); };
    if (key.rfind(kChangePrefix, 0) == 0) return change_text(after(kChangePrefix));
    if (key.rfind(kAboutPrefix, 0) == 0) {
        const std::vector<std::string> lines = about_lines();
        return after(kAboutPrefix) < lines.size() ? lines[after(kAboutPrefix)] : std::string();
    }
    if (key == kReportWhere) return report_where_;
    if (key == kPictureRuns) {
        GameMenu& self = const_cast<GameMenu&>(*this);  // NOLINT(cppcoreguidelines-pro-type-const-cast): get() reads staged values and changes nothing
        return presentation::style_runs(presentation::picture_style({{"enhanced", self.get("enhanced")}, {"hd_profile", self.get("hd_profile")}, {"render_scale", self.get("render_scale")}}));
    }
    if (key == kSoundDevice) return hooks_.sound_device ? hooks_.sound_device() : std::string("None");
    if (key == kSettingsFile) return settings_path();
    return std::nullopt;
}

std::string GameMenu::for_this_run(const std::string& key) const {
    const auto chosen = for_this_run_.find(key);
    return chosen != for_this_run_.end() ? chosen->second : presentation::setting_default(key);
}

std::string GameMenu::get(const std::string& key) {
    using namespace presentation;
    if (const std::optional<std::string> shown = shown_only(key)) return *shown;
    if (key == kPadLayoutKey) return pad_layout_of(pad_rows());
    if (key.rfind(kMenuOnly, 0) == 0) return for_this_run(key);
    if (const std::string* staged = stage_.value(key)) return *staged;
    const auto found = settings_.find(key);
    return found != settings_.end() ? found->second : setting_default(key);
}

void GameMenu::set(const std::string& key, const std::string& value) {
    if (key == presentation::kPadLayoutKey) {  // a view of the five settings: custom is what they are, not something to pick
        if (const presentation::PadLayout* layout = presentation::find_pad_layout(value)) {
            for (const auto& [pad_key, names] : presentation::rows_of(*layout)) set(pad_key, presentation::join_binding(names));
        }
        return;
    }
    if (key.rfind(presentation::kMenuOnly, 0) == 0) {
        for_this_run_[key] = value;
        return;
    }
    const presentation::MenuItem* row = row_of(key);
    stage_.stage(key, row != nullptr ? row->label : key, get(key), value);
    if (hooks_.preview) hooks_.preview(key, value);
}

bool GameMenu::set_binding(const std::string& key, std::size_t slot, const std::string& name) {
    using namespace presentation;
    if (key.rfind("pad_", 0) == 0) {
        BindingRows pad = pad_rows();
        const BindingRows before = pad;
        if (!is_pad_button(name) || !pad_rebind(pad, key, slot, name)) return false;
        for (const auto& [changed, names] : pad) {
            if (names != before.at(changed)) set(changed, join_binding(names));
        }
        return true;
    }
    BindingRows rows;
    for (const MenuItem& row : built_in_menus().at(kScreenKeys).items) {
        if (row.type == ItemType::Binding) rows[row.key] = split_binding(get(row.key));
    }
    const BindingRows before = rows;
    if (!rebind(rows, key, slot, name)) return false;
    for (const auto& [changed, names] : rows) {
        if (names != before.at(changed)) set(changed, join_binding(names));
    }
    return true;
}

}  // namespace app
