// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "app/game_folder.hpp"

#include <SDL.h>
#ifdef _WIN32
#include <windows.h>
#include <shobjidl.h>
#else
#include <unistd.h>
#endif

#include <array>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <optional>
#include <variant>
#include <vector>

#include "app/notice.hpp"
#include "app/settings.hpp"
#include "core/game_files.hpp"

namespace fs = std::filesystem;

namespace app {
namespace {

constexpr const char* kFilesThere = "PRE2.SQZ";
bool full_screen = false;  // plays_full_screen's

// The folder itself, an install's root with the files under its data folder, or a folder with PREH2 copied into it.
fs::path files_under(const fs::path& given) {
    const std::string in_data = core::path_in(core::path_in(given.string(), "data"), "PREH2");
    for (const std::string& folder : {given.string(), in_data, core::path_in(given.string(), "PREH2")}) {
        if (fs::exists(core::path_in(folder, kFilesThere))) return folder;
    }
    return given;
}

// Whether it opens, and if not, what's wrong.
std::string what_is_wrong(const fs::path& folder) {
    const auto opened = core::GameFiles::open(folder.string());
    if (const auto* error = std::get_if<core::OpenError>(&opened)) return error->file + ": " + error->reason;
    return {};
}

// Where an install is likely to be. They're looked through for the game's files, as the source doesn't name it.
std::vector<fs::path> usual_places() {
    std::vector<fs::path> places;
    if (std::getenv("LAETOLI_NO_SEARCH") != nullptr) return places;
    const auto each_under = [&](const fs::path& root, const fs::path& then) {
        std::error_code error;
        for (const fs::directory_entry& entry : fs::directory_iterator(root, error)) places.push_back(entry.path() / then);
    };
    if (const char* home = std::getenv("HOME")) each_under(fs::path(home) / "GOG Games", "");
#ifdef __APPLE__
    each_under("/Applications", fs::path("Contents") / "Resources" / "game");
#endif
#ifdef _WIN32
    each_under("C:\\GOG Games", "");  // where GOG's installer puts a game unless told otherwise
#endif
    return places;
}

// Nobody's at a terminal to read why. LAETOLI_NO_GUI and LAETOLI_FORCE_GUI are for tests.
bool started_by_a_click() {
    if (std::getenv("LAETOLI_NO_GUI") != nullptr) return false;
    if (std::getenv("LAETOLI_FORCE_GUI") != nullptr) return true;
#ifdef _WIN32
    // A console shared with no other process is the one Windows made for a double-click; a terminal's is shared.
    std::array<DWORD, 2> processes{};
    return GetConsoleProcessList(processes.data(), static_cast<DWORD>(processes.size())) <= 1;
#else
    return isatty(STDIN_FILENO) == 0 && isatty(STDERR_FILENO) == 0;
#endif
}

#ifdef _WIN32
// The shell's own folder dialog.
std::optional<std::string> windows_folder_dialog() {
    std::optional<std::string> chosen;
    const bool started = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE));
    IFileOpenDialog* dialog = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dialog)))) {
        FILEOPENDIALOGOPTIONS options = 0;
        dialog->GetOptions(&options);
        dialog->SetOptions(options | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
        dialog->SetTitle(L"Select your game folder");
        IShellItem* item = nullptr;
        if (SUCCEEDED(dialog->Show(nullptr)) && SUCCEEDED(dialog->GetResult(&item))) {
            PWSTR path = nullptr;
            if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path))) {
                chosen = fs::path(path).string();
                CoTaskMemFree(path);
            }
            item->Release();
        }
        dialog->Release();
    }
    if (started) CoUninitialize();
    return chosen;
}
#else
std::optional<std::string> line_from(const char* command) {
    FILE* pipe = popen(command, "r");  // NOLINT(bugprone-command-processor): only the fixed commands below
    if (pipe == nullptr) return std::nullopt;
    std::array<char, 4096> text{};
    const bool got = std::fgets(text.data(), static_cast<int>(text.size()), pipe) != nullptr;
    if (pclose(pipe) != 0 || !got) return std::nullopt;
    std::string line = text.data();
    while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) line.pop_back();
    return line;
}
#endif

std::optional<std::string> pick_folder() {
    if (const char* forced = std::getenv("LAETOLI_FIRSTRUN_DIR")) return std::string(forced);
#if defined(_WIN32)
    return windows_folder_dialog();
#elif defined(__APPLE__)
    return line_from("osascript -e 'POSIX path of (choose folder with prompt \"Select your game folder\")' 2>/dev/null");
#else
    if (auto chosen = line_from("zenity --file-selection --directory --title='Select your game folder' 2>/dev/null")) return chosen;
    return line_from("kdialog --getexistingdirectory ~ --title 'Select your game folder' 2>/dev/null");
#endif
}

// A folder as a player would look for it: whole, not from wherever the launcher stood.
std::string shown(const fs::path& folder) {
    std::error_code error;
    const fs::path whole = fs::absolute(folder, error).lexically_normal();
    return error ? folder.string() : whole.string();
}

// Nobody at a terminal to read stderr: a click started it, or it fills the screen, as a handheld's launcher has it.
bool nobody_to_read() { return started_by_a_click() || (full_screen && std::getenv("LAETOLI_NO_GUI") == nullptr); }

enum class Answer { Locate, Get, Quit, NoBox };

// Olduvai's first-run box: Quit, get the game, or find its folder. LAETOLI_FIRSTRUN_ANSWER answers for a test: locate, nobox or quit.
Answer ask(const std::string& text) {
    if (const char* forced = std::getenv("LAETOLI_FIRSTRUN_ANSWER")) {
        const std::string answer = forced;
        return answer == "locate" ? Answer::Locate : answer == "nobox" ? Answer::NoBox : Answer::Quit;
    }
    const std::array<SDL_MessageBoxButtonData, 3> buttons{{{SDL_MESSAGEBOX_BUTTON_ESCAPEKEY_DEFAULT, 0, "Quit"},
                                                           {0, 1, "Get the game (GOG)"},
                                                           {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 2, "Locate game folder..."}}};
    SDL_MessageBoxData box{};
    box.flags = SDL_MESSAGEBOX_INFORMATION;
    box.title = "Laetoli - game files needed";
    box.message = text.c_str();
    box.numbuttons = static_cast<int>(buttons.size());
    box.buttons = buttons.data();
    int chosen = 0;
    if (SDL_ShowMessageBox(&box, &chosen) != 0) return Answer::NoBox;  // a handheld's KMSDRM has none: the page is drawn instead
    return chosen == 2 ? Answer::Locate : chosen == 1 ? Answer::Get : Answer::Quit;
}

// Asked once the folder's found, as Olduvai does; Options changes it later. With no box, or a test that didn't say
// (LAETOLI_FIRSTRUN_STYLE: classic or enhanced), nothing's written and the screen's style stands (panel_style).
void ask_style(Settings& settings) {
    std::string style;
    if (const char* forced = std::getenv("LAETOLI_FIRSTRUN_STYLE")) {
        style = forced;
    } else if (std::getenv("LAETOLI_FIRSTRUN_ANSWER") == nullptr) {
        const std::array<SDL_MessageBoxButtonData, 2> buttons{{{0, 0, "Classic"}, {SDL_MESSAGEBOX_BUTTON_RETURNKEY_DEFAULT, 1, "Enhanced"}}};
        SDL_MessageBoxData box{};
        box.flags = SDL_MESSAGEBOX_INFORMATION;
        box.title = "Laetoli - style";
        box.message = "How should it look?\n\nClassic: the original's picture, pixel for pixel.\nEnhanced: smooth, sharp and wider, at any size.\n\nOptions, Style changes it at any time.";
        box.numbuttons = static_cast<int>(buttons.size());
        box.buttons = buttons.data();
        int chosen = -1;
        if (SDL_ShowMessageBox(&box, &chosen) == 0 && chosen >= 0) style = chosen == 1 ? "enhanced" : "classic";
    }
    if (style == "enhanced") {
        for (const auto& [key, value] : enhanced_style()) settings[key] = value;
    } else if (style == "classic") {
        settings["enhanced"] = "false";
    }
}

// Olduvai's page, for where no box can be shown.
std::vector<std::string> missing_files_lines(const fs::path& tried, const std::string& problem) {
    return {"Laetoli - game files needed", "", "Copy your own copy of the game's files, PRE2.SQZ and the rest, into:", shown(tried), "", problem, "",
            "GOG's release and Titus's 1995 CD are tested and work: both are the original DOS game.",
            "Other DOS copies work if they hold the same build, but none has been tested.", "", "Press any button to exit."};
}

// Until there's a folder that opens, or the player would rather not.
std::string ask_for_folder(const fs::path& tried, std::string problem, bool style_given) {
    constexpr int kTries = 8;
    constexpr const char* kGetTheGame = "https://github.com/ksokolowski/laetoli#getting-the-game";  // the README's, which links GOG
    std::string text = "Laetoli needs your own copy of the game's files: it ships none of the game.\n\nNothing usable was found in:\n  " + shown(tried) + "\n" + problem +
                       "\n\nGOG's release and Titus's 1995 CD are tested and work: both are the original DOS game. Other DOS copies work if they hold the same build, but none has been tested.";
    for (int i = 0; i < kTries; ++i) {
        const Answer answer = ask(text);
        if (answer == Answer::NoBox) show_text_screen(missing_files_lines(tried, problem));
        if (answer == Answer::Get) SDL_OpenURL(kGetTheGame);
        if (answer == Answer::Get) continue;
        if (answer != Answer::Locate) return {};
        const std::optional<std::string> picked = pick_folder();
        if (!picked.has_value()) continue;
        const fs::path folder = files_under(*picked);
        problem = what_is_wrong(folder);
        if (problem.empty()) {
            Settings settings = load_settings();
            settings["game_dir"] = fs::path(*picked).string();
            if (!style_given) ask_style(settings);
            if (!save_settings(settings)) std::fprintf(stderr, "%s: couldn't be written\n", settings_path().c_str());
            return folder.string();
        }
        if (std::getenv("LAETOLI_FIRSTRUN_ANSWER") != nullptr) return {};
        text = "That folder doesn't hold the game's files:\n  " + shown(*picked) + "\n" + problem + "\n\nChoose the folder with PRE2.SQZ in it.";
    }
    return {};
}

}  // namespace

std::string find_game_folder(const Options& o) {
    const bool asked_for = o.game_dir != ".";
    const Settings settings = load_settings();
    const auto setting = settings.find("game_dir");
    const bool from_settings = !asked_for && setting != settings.end();
    const fs::path first = files_under(asked_for ? o.game_dir : from_settings ? setting->second : o.game_dir);
    const std::string problem = what_is_wrong(first);
    if (problem.empty()) return first.string();
    if (!asked_for && !from_settings) {
        for (const fs::path& place : usual_places()) {
            const fs::path folder = files_under(place);
            if (what_is_wrong(folder).empty()) return folder.string();
        }
    }
    std::fprintf(stderr, "%s: %s\nLaetoli needs your own copy of the game's files. Name their folder with --game-dir.\n", first.string().c_str(), problem.c_str());
    return nobody_to_read() ? ask_for_folder(first, problem, !o.profile.empty()) : std::string();
}

int say_why_it_stopped(const char* lead, const char* what) noexcept {
    std::fprintf(stderr, "%s%s\n", lead, what);
    if (nobody_to_read()) {
        std::array<char, 1024> text{};
        std::snprintf(text.data(), text.size(), "%s%s", lead, what);
        if (SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Laetoli", text.data(), nullptr) != 0) {
            try {
                std::vector<std::string> lines{"Laetoli stopped", ""};
                for (std::string& line : wrapped(text.data(), 60)) lines.push_back(std::move(line));
                lines.insert(lines.end(), {"", "Press any button to exit."});
                show_text_screen(lines);
            } catch (...) {  // said on stderr already; a failure here mustn't hide that
                std::fputs("the page saying so couldn't be drawn\n", stderr);
            }
        }
    }
    return 1;
}

void plays_full_screen(bool on) { full_screen = on; }

}  // namespace app
