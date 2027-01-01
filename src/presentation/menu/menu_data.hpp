// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <set>
#include <string>

#include "presentation/menu/menu.hpp"

namespace presentation {

// Every menu's screens, from one table, in menu_data.cpp.
const MenuModel& built_in_menus();

// A setting's value with nothing in the file. Empty for one with no default.
std::string setting_default(const std::string& key);

// A screen and everything its submenus reach.
std::set<std::string> screens_under(const MenuModel& model, const std::string& root);

// The names of what a menu's rows ask for, and the screens it opens on.
inline constexpr const char* kActionResume = "resume";
inline constexpr const char* kActionToTitle = "to_title";
inline constexpr const char* kActionExit = "exit";
inline constexpr const char* kActionRestart = "restart";
inline constexpr const char* kActionSave = "save";
inline constexpr const char* kActionLoad = "load";
inline constexpr const char* kActionStart = "start";
inline constexpr const char* kStartLevel = "menu.level";  // the index, as text. This and the next are the title's, for this run
inline constexpr const char* kStartDifficulty = "menu.difficulty";
inline constexpr const char* kMenuOnly = "menu.";
inline constexpr const char* kActionRefill = "refill";
inline constexpr const char* kActionBeatBoss = "beat_boss";
inline constexpr const char* kActionWarp = "warp";
inline constexpr const char* kActionSpawnPrefix = "spawn.";  // and its place in the list
inline constexpr const char* kActionLights = "lights";
inline constexpr const char* kRowGod = "menu.god";  // core::God, as a number
inline constexpr const char* kRowLives = "menu.lives";
inline constexpr const char* kRowSecrets = "menu.secrets";
inline constexpr const char* kRowWarps = "menu.warps";
inline constexpr const char* kActionFinish = "finish";
inline constexpr const char* kWarpLevel = "menu.warp";
inline constexpr const char* kScreenPauseCheats = "pause_cheats";
inline constexpr const char* kScreenCheats = "cheats";
inline constexpr const char* kActionEditNotes = "edit_notes";
inline constexpr const char* kActionWriteReport = "write_report";
inline constexpr const char* kReportTag = "menu.report_tag";
inline constexpr const char* kReportRepeats = "menu.report_repeats";
inline constexpr const char* kReportNotes = "menu.report_notes";
inline constexpr const char* kReportWhere = "report_where";
inline constexpr const char* kAboutPrefix = "about.";  // a readout's key: that line of About
inline constexpr std::size_t kAboutRows = 10;
inline constexpr const char* kScreenReport = "report";
inline constexpr const char* kScreenReportDone = "report_done";
inline constexpr const char* kActionApply = "apply";
inline constexpr const char* kActionDiscard = "discard";
inline constexpr const char* kActionResetKeys = "reset_keys";
inline constexpr const char* kScreenKeys = "keys";
inline constexpr const char* kScreenPad = "pad";
inline constexpr const char* kActionResetPad = "reset_pad";
inline constexpr const char* kScreenOptions = "options";
inline constexpr const char* kScreenConfirm = "confirm";
inline constexpr const char* kScreenSaveFailed = "save_failed";
inline constexpr const char* kChangePrefix = "change.";  // a readout's key: the staged change of that number
inline constexpr const char* kSoundDevice = "sound_device";
inline constexpr const char* kPictureRuns = "picture_runs";  // what the style runs, in words
inline constexpr const char* kSettingsFile = "settings_file";
inline constexpr const char* kScreenTitle = "title";
inline constexpr const char* kScreenPause = "pause";
inline constexpr const char* kScreenOnlyExit = "only_exit";

}  // namespace presentation
