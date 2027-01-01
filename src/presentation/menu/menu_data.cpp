// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "presentation/menu/menu_data.hpp"
#include "presentation/input/pad_layout.hpp"

#include <map>
#include <vector>

#include "presentation/enhance/upscale.hpp"
#include "presentation/input/action_map.hpp"

namespace presentation {
namespace {

MenuItem submenu(const char* label, const char* target) {
    MenuItem item;
    item.type = ItemType::Submenu;
    item.label = label;
    item.target = target;
    return item;
}

MenuItem action(const char* label, const char* name) {
    MenuItem item;
    item.type = ItemType::Action;
    item.label = label;
    item.target = name;
    return item;
}

MenuItem back(const char* label = "Back") {
    MenuItem item;
    item.type = ItemType::Back;
    item.label = label;
    return item;
}

MenuItem choice(const char* label, const char* key, std::vector<std::string> values, std::vector<std::string> value_labels) {
    MenuItem item;
    item.type = ItemType::Choice;
    item.label = label;
    item.key = key;
    item.values = std::move(values);
    item.value_labels = std::move(value_labels);
    return item;
}

MenuItem slider(const char* label, const char* key, int step) {
    MenuItem item;
    item.type = ItemType::Slider;
    item.label = label;
    item.key = key;
    item.max = 100;
    item.step = step;
    return item;
}

MenuItem binding(const char* label, const char* key) {
    MenuItem item;
    item.type = ItemType::Binding;
    item.label = label;
    item.key = key;
    return item;
}

MenuItem readout(const std::string& label, const std::string& key = {}) {
    MenuItem item;
    item.label = label;
    item.key = key;
    return item;
}

MenuItem level_row(const char* label, const char* name, const char* key) {
    constexpr int kLevels = 16;
    MenuItem item = action(label, name);
    item.key = key;
    for (int level = 0; level < kLevels; ++level) {
        item.values.push_back(std::to_string(level));
        item.value_labels.push_back("Level " + std::to_string(level + 1));
    }
    return item;
}

MenuItem toggle(const char* label, const char* key) {
    MenuItem item;
    item.type = ItemType::Toggle;
    item.label = label;
    item.key = key;
    return item;
}

// What helps a player along, each by its place in systems::kCheatPickups. The weapons are named by their looks.
MenuScreen give_screen() {
    MenuScreen screen{"Give", {}};
    const std::vector<std::pair<int, const char*>> rows{{3, "Extra life"}, {2, "Bomb"}, {4, "Club"}, {5, "Hammer"}, {6, "Hatchet"}, {7, "Battle axe"}};
    for (const auto& [place, label] : rows) {
        const std::string name = kActionSpawnPrefix + std::to_string(place);
        screen.items.push_back(action(label, name.c_str()));
    }
    screen.items.push_back(back());
    return screen;
}

MenuScreen report_screen() {
    MenuItem notes;
    notes.type = ItemType::Text;
    notes.label = "Notes";
    notes.key = kReportNotes;
    notes.target = kActionEditNotes;
    return {"Bug report",
            {choice("Tag", kReportTag, {"gameplay", "collision", "visual", "entity", "audio", "crash", "other"}, {"Gameplay", "Collision", "Visual", "Entity", "Sound", "Crash", "Other"}),
             choice("Happens", kReportRepeats, {"every", "sometimes", "once", "unknown"}, {"Every time", "Sometimes", "Once", "Don't know"}), notes, action("Write the report", kActionWriteReport), back("Cancel")}};
}

MenuScreen about_screen() {
    MenuScreen screen{"About", {}};
    for (std::size_t i = 0; i < kAboutRows; ++i) screen.items.push_back(readout("", kAboutPrefix + std::to_string(i)));
    screen.items.push_back(back());
    return screen;
}

// Enhanced's tuning, and the picture's shape for both styles. Olduvai's names, so a player of both finds them alike.
MenuScreen video_screen() {
    std::vector<std::string> profiles;
    std::vector<std::string> labels;
    for (const std::string& profile : enhance::supported_hd_profiles()) {
        profiles.push_back(profile);
        labels.push_back(enhance::hd_profile_label(profile));
    }
    std::vector<std::string> scales;
    for (int scale = 2; scale <= enhance::kMaxHdScale; ++scale) scales.push_back(std::to_string(scale));
    return {"Video",
            {choice("Upscaler", "hd_profile", profiles, labels), choice("Render scale", "render_scale", scales, scales), readout("Runs", kPictureRuns),
             choice("Picture", "aspect", {"keep", "4:3", "stretch", "widescreen"}, {"Game's shape", "4:3", "Stretch", "Widescreen"}),
             choice("Backdrop", "backdrop_fill", {"recipes", "mirror"}, {"Made to fit", "Mirrored"}), choice("Enemies spawn", "spawn_view", {"game", "picture"}, {"Game's view", "Wider (changes play)"}),
             choice("Motion", "smooth_motion", {"true", "false"}, {"Smooth", "Page by page"}),
             choice("Dither", "dither_smoothing", {"off", "smooth", "smoother"}, {"As drawn", "Smoothed", "Smoothed more"}),
             choice("Colour range", "colour_range", {"game", "full"}, {"Game's", "Full"}), choice("Colours", "colours", {"drawn", "vivid"}, {"As drawn", "Vivid"}),
             choice("Sky", "sky", {"drawn", "gradient"}, {"As drawn", "Gradient"}), back()}};
}

MenuScreen confirm_screen() {
    constexpr int kChangesShown = 8;
    MenuScreen screen{"Apply changes?", {}};
    for (int i = 0; i < kChangesShown; ++i) screen.items.push_back(readout("", kChangePrefix + std::to_string(i)));
    screen.items.push_back(action("Apply", kActionApply));
    screen.items.push_back(action("Discard", kActionDiscard));
    return screen;
}

MenuModel make_menus() {
    MenuModel m;
    m[kScreenTitle] = {"LAETOLI", {level_row("Start game", kActionStart, kStartLevel), choice("Difficulty", kStartDifficulty, {"beginner", "expert"}, {"Beginner", "Expert"}), action("Continue", kActionLoad), submenu("Options", kScreenOptions), submenu("About", "about"), submenu("Quit", "ask_exit"), back("Close")}};
    m[kScreenPause] = {"Paused", {action("Resume", kActionResume), submenu("Options", kScreenOptions), submenu("Restart level", "ask_restart"), action("Save", kActionSave), action("Load", kActionLoad), submenu("Quit", "quit")}};
    m[kScreenOnlyExit] = {"Paused", {action("Resume", kActionResume), submenu("Options", kScreenOptions), submenu("Exit game", "ask_exit")}};
    m[kScreenPauseCheats] = m[kScreenPause];
    m[kScreenPauseCheats].items.insert(m[kScreenPauseCheats].items.begin() + 2, submenu("Cheats", kScreenCheats));
    m[kScreenCheats] = {"Cheats",
                        {choice("God mode", kRowGod, {"0", "1", "2"}, {"Off", "No damage", "Untouchable"}), toggle("Infinite lives", kRowLives), action("Refill energy", kActionRefill), submenu("Give", "give"),
                         action("Switch the lights", kActionLights), level_row("Warp to", kActionWarp, kWarpLevel), action("Beat the boss", kActionBeatBoss), action("Finish the level", kActionFinish), toggle("Show secrets", kRowSecrets), toggle("Show warps", kRowWarps), back()}};
    m["give"] = give_screen();
    m["about"] = about_screen();
    m[kScreenReport] = report_screen();
    m[kScreenReportDone] = {"Bug report", {readout("Written to:"), readout("", kReportWhere), back("OK")}};
    m["quit"] = {"Quit", {submenu("Quit to title", "ask_title"), submenu("Exit game", "ask_exit"), back()}};
    // Each asks with No first, so a double press never leaves by accident.
    m["ask_title"] = {"Quit to the title?", {back("No"), action("Yes", kActionToTitle)}};
    m["ask_restart"] = {"Restart this level?", {back("No"), action("Yes", kActionRestart)}};
    m["ask_exit"] = {"Exit the game?", {back("No"), action("Yes", kActionExit)}};
    m[kScreenOptions] = {"Options", {choice("Style", "enhanced", {"false", "true"}, {"Classic", "Enhanced"}), submenu("Video", "video"), submenu("Sound", "sound"), submenu("Controls", "controls"), back()}};
    m["video"] = video_screen();
    m["controls"] = {"Controls", {submenu("Keyboard", kScreenKeys), submenu("Gamepad", kScreenPad), back()}};
    m[kScreenPad] = {"Gamepad",
                     {choice("Layout", kPadLayoutKey, {"xbox", "nintendo", kCustomPadLayout}, {"Xbox", "Nintendo", "Custom"}), binding("Jump", "pad_jump"), binding("Attack", "pad_attack"),
                      binding("Menu", "pad_menu"), binding("Back", "pad_back"), action("Reset to defaults", kActionResetPad), back()}};
    m[kScreenKeys] = {"Keyboard",
                      {binding("Left", "key_left"), binding("Right", "key_right"), binding("Jump", "key_up"), binding("Down", "key_down"), binding("Attack", "key_attack"), binding("Centre", "key_centre"),
                       binding("Pause", "key_pause"), binding("Give up", "key_give_up"), binding("End game", "key_end_game"), binding("Menu", "key_quit"), binding("Report", "key_report"),
                       action("Reset to defaults", kActionResetKeys), back()}};
    m["sound"] = {"Sound",
                  {choice("Quality", "audio", {"hq", "faithful", "off"}, {"High", "Original", "Off"}), slider("Music volume", "music_volume", 5), slider("Effects volume", "sfx_volume", 5),
                   slider("Stereo", "stereo", 10), readout("Device", kSoundDevice), back()}};
    m[kScreenConfirm] = confirm_screen();
    m[kScreenSaveFailed] = {"Couldn't save", {readout("It works for now. Not written:"), readout("", kSettingsFile), back("OK")}};
    return m;
}

}  // namespace

std::string setting_default(const std::string& key) {
    static const std::map<std::string, std::string> kDefaults{{"audio", "hq"}, {"music_volume", "100"}, {"sfx_volume", "100"}, {"stereo", "50"}, {kStartLevel, "0"}, {kStartDifficulty, "beginner"}, {kWarpLevel, "0"}, {kReportTag, "gameplay"}, {kReportRepeats, "unknown"}, {kRowGod, "0"}, {kRowLives, "0"}, {kRowSecrets, "0"}, {kRowWarps, "0"}, {"enhanced", "false"}, {"hd_profile", "omniscale"}, {"render_scale", "4"}, {"aspect", "keep"}, {"spawn_view", "game"}, {"smooth_motion", "true"}, {"dither_smoothing", "smooth"}, {"colour_range", "full"}, {"colours", "vivid"}, {"sky", "gradient"}, {"backdrop_fill", "recipes"}};
    const auto found = kDefaults.find(key);
    if (found != kDefaults.end()) return found->second;
    for (const ActionKeys& action : kActionKeys) {
        if (action.setting != nullptr && key == action.setting) return action.defaults;
        if (action.pad_setting != nullptr && key == action.pad_setting) return action.pad_defaults;
    }
    return {};
}

std::set<std::string> screens_under(const MenuModel& model, const std::string& root) {
    std::set<std::string> found{root};
    std::vector<std::string> waiting{root};
    while (!waiting.empty()) {
        const std::string now = waiting.back();
        waiting.pop_back();
        const auto screen = model.find(now);
        if (screen == model.end()) continue;
        for (const MenuItem& item : screen->second.items) {
            if (item.type == ItemType::Submenu && found.insert(item.target).second) waiting.push_back(item.target);
        }
    }
    return found;
}

const MenuModel& built_in_menus() {
    static const MenuModel kMenus = make_menus();
    return kMenus;
}

}  // namespace presentation
