// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <set>
#include <string>

#include "app/settings.hpp"
#include "core/state.hpp"
#include "presentation/menu/menu.hpp"
#include "presentation/menu/rebind.hpp"
#include "presentation/menu/note_editor.hpp"
#include "presentation/menu/settings_stage.hpp"

namespace app {

// What's on when the menu key goes down, which says what the menu can offer.
enum class MenuPlace { Title, Level, OnlyExit };

// Which screen the key that opened it asks for.
enum class MenuOpening { Usual, Cheats, Report };

struct ReportForm {
    std::string tag;
    std::string happens;
    std::string notes;
};

// What the menu asked of the game when it closed. Nothing's touched before then, so the game can't move while it's up.
enum class MenuAsked { Nothing, ToTitle, Exit, Restart, Start, Refill, BeatBoss, Warp, Spawn, Lights, Save, Load, Finish };

// The menus as the game has them: the machine, and the values it edits. Keys come by place, as press codes.
class GameMenu : private presentation::MenuValues {
public:
    // What's outside the menu and hears about its settings. None of them is needed.
    struct Hooks {
        std::function<void(const std::string& key, const std::string& value)> preview;  // a staged change, or one put back: to hear it now
        std::function<void(const Settings&)> applied;
        std::function<std::string()> sound_device;  // how the sound's getting on, to show
        std::function<std::string(const ReportForm&)> report;  // writes one, and says where. Empty if it couldn't
        std::function<void(bool)> typing;                       // the editor's opened, or closed: to take the keyboard's text, or stop
    };

    explicit GameMenu(Hooks hooks);

    // With cheats on the pause menu offers them, set as the game has them now.
    void open(MenuPlace place, MenuOpening opening, bool cheats, const core::Cheats& now);
    bool is_open() const { return menu_.is_open(); }
    void key(std::uint8_t code);
    // With the editor open it hears let-gos too, and what's typed as text.
    void key(std::uint8_t code, bool pressed);
    void type(const std::string& typed);
    const presentation::NoteEditor* editor() const { return editor_ ? &*editor_ : nullptr; }
    void tick() { menu_.tick(); }
    // A pad's row is waiting for a button, which it then takes by name.
    bool wants_pad_button() const;
    void pad_button(const std::string& name);
    MenuAsked asked() const { return asked_; }
    // What Start asked for.
    int start_level();
    bool start_expert();
    int warp_level();
    int spawn_place() const { return spawn_place_; }
    int god();  // core::God, as a number
    bool endless_lives();
    bool show_secrets();
    bool show_warps();
    const presentation::Menu& menu() const { return menu_; }

private:
    std::string get(const std::string& key) override;
    void set(const std::string& key, const std::string& value) override;
    bool set_binding(const std::string& key, std::size_t slot, const std::string& name) override;
    std::string binding_label(const std::string& key, const std::string& name) override;
    presentation::BindingRows pad_rows();
    void reset_pad();
    void run_action(const std::string& action);
    void ask(MenuAsked what);
    void follow_options();
    void capture_key(std::uint8_t code);
    void edit_key(std::uint8_t code, bool pressed);
    void close_editor(bool save);
    void write_report();
    void reset_keys();
    void apply();
    void discard();
    std::string change_text(std::size_t at) const;
    std::optional<std::string> shown_only(const std::string& key) const;
    std::string for_this_run(const std::string& key) const;

    Hooks hooks_;
    Settings settings_;
    Settings for_this_run_;  // the title's choices, which aren't Options
    presentation::SettingsStage stage_;
    std::set<std::string> options_;
    bool was_in_options_ = false;
    presentation::Menu menu_;
    MenuAsked asked_ = MenuAsked::Nothing;
    int spawn_place_ = 0;
    std::optional<presentation::NoteEditor> editor_;
    std::string report_where_;
};

}  // namespace app
