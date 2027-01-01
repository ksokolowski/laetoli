// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "app/settings.hpp"

#include <cctype>
#include <cstddef>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <utility>

#include "presentation/input/binding_slots.hpp"
#include "presentation/input/pad_layout.hpp"
#include "presentation/menu/menu_data.hpp"

namespace app {
namespace {

// A cursor over the settings text.
class FlatJsonReader {
public:
    explicit FlatJsonReader(const std::string& text) : text_(text) {}

    bool at(char c) const { return i_ < text_.size() && text_[i_] == c; }
    bool done() const { return i_ >= text_.size(); }
    void advance() { ++i_; }

    void skip_space() {
        while (i_ < text_.size() && std::isspace(static_cast<unsigned char>(text_[i_])) != 0) ++i_;
    }

    // A quoted string, from its opening quote. An escaped character other than these stands for itself.
    std::string read_string() {
        std::string s;
        ++i_;
        while (i_ < text_.size() && text_[i_] != '"') {
            if (text_[i_] == '\\' && i_ + 1 < text_.size()) {
                s += unescape(text_[i_ + 1]);
                i_ += 2;
            } else {
                s += text_[i_++];
            }
        }
        ++i_;
        return s;
    }

    // A number, bool or null: up to the next ',' or '}', without its spaces.
    std::string read_bare() {
        std::string s;
        for (; i_ < text_.size() && text_[i_] != ',' && text_[i_] != '}'; ++i_) {
            if (std::isspace(static_cast<unsigned char>(text_[i_])) == 0) s += text_[i_];
        }
        return s;
    }

private:
    static char unescape(char e) {
        switch (e) {
            case 'n': return '\n';
            case 't': return '\t';
            case 'r': return '\r';
            default: return e;
        }
    }

    const std::string& text_;
    std::size_t i_ = 0;
};

bool ignored = false;
bool read_only = false;
Settings panel;  // use_panel_style's
Settings pad_defaults;  // use_pad_defaults'
Settings profile;  // use_profile's, less what the player has changed since

std::string quoted(const std::string& text) {
    std::string out = "\"";
    for (const char c : text) {
        if (c == '"' || c == '\\') out += '\\';
        if (c == '\n') {
            out += "\\n";
        } else {
            out += c;
        }
    }
    return out + "\"";
}

// A number or a bool goes back as it came.
bool is_bare(const std::string& value) {
    if (value == "true" || value == "false") return true;
    return !value.empty() && value.find_first_not_of("0123456789") == std::string::npos;
}

// What a run with no profile has.
Settings settings_beneath() {
    if (ignored) return {};
    Settings read;
    if (const std::ifstream in(settings_path()); in) {
        std::stringstream text;
        text << in.rdbuf();
        read = parse_settings(text.str());
    }
    if (read.count("enhanced") == 0) read.insert(panel.begin(), panel.end());  // the file's own keys stay as they are
    read.insert(pad_defaults.begin(), pad_defaults.end());
    return read;
}

// A key still as the profile set it goes back to what's beneath. One the player has changed is theirs from now on.
Settings without_profile(Settings settings) {
    const Settings beneath = settings_beneath();
    for (auto pin = profile.begin(); pin != profile.end();) {
        const auto now = settings.find(pin->first);
        if (now == settings.end() || now->second != pin->second) {
            pin = profile.erase(pin);
            continue;
        }
        settings.erase(now);
        if (const auto own = beneath.find(pin->first); own != beneath.end()) settings.insert(*own);
        ++pin;
    }
    return settings;
}

}  // namespace

Settings parse_settings(const std::string& text) {
    Settings out;
    FlatJsonReader r(text);
    r.skip_space();
    if (!r.at('{')) return out;
    r.advance();
    while (!r.done()) {
        r.skip_space();
        if (!r.at('"')) break;
        const std::string key = r.read_string();
        r.skip_space();
        if (!r.at(':')) break;
        r.advance();
        r.skip_space();
        out[key] = r.at('"') ? r.read_string() : r.read_bare();
        r.skip_space();
        if (r.at(',')) r.advance();
    }
    return out;
}

std::string settings_path() {
    const char* xdg = std::getenv("XDG_CONFIG_HOME");
    if (xdg != nullptr && *xdg != '\0') return std::string(xdg) + "/laetoli/play.json";
#ifdef _WIN32
    // Neither XDG_CONFIG_HOME nor HOME is set by a launch from Explorer.
    if (const char* appdata = std::getenv("APPDATA"); appdata != nullptr && *appdata != '\0') return std::string(appdata) + "\\laetoli\\play.json";
#endif
    const char* home = std::getenv("HOME");
    return std::string(home != nullptr ? home : ".") + "/.config/laetoli/play.json";
}

Settings load_settings() {
    Settings settings = settings_beneath();
    for (const auto& [key, value] : profile) settings[key] = value;
    return settings;
}

bool save_settings(const Settings& run_settings) {
    if (ignored || read_only) return false;
    const Settings settings = without_profile(run_settings);
    const std::filesystem::path path(settings_path());
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);
    if (error) return false;
    std::filesystem::path temporary = path;
    temporary += ".new";
    {
        std::ofstream out(temporary, std::ios::binary);
        out << "{\n";
        std::size_t left = settings.size();
        for (const auto& [key, value] : settings) out << "  " << quoted(key) << ": " << (is_bare(value) ? value : quoted(value)) << (--left != 0 ? ",\n" : "\n");
        out << "}\n";
        if (!out) return false;
    }
    std::filesystem::rename(temporary, path, error);  // whole or not at all: a crash mustn't leave half a file
    return !error;
}

void ignore_settings_file() { ignored = true; }

Settings panel_style(int width, int height, int cores) {
    constexpr int kTallEnough = 600;  // the A12's 1024x600, the shortest panel measured at xBRF ×2
    constexpr int kCoresEnough = 4;   // its four Cortex-A7s share a page's upscaling
    if (height >= kTallEnough && cores >= kCoresEnough) return enhanced_style();
    const bool narrow = static_cast<long>(width) * 10 < static_cast<long>(height) * 16;  // narrower than the game's 16:10, as Olduvai's auto
    if (narrow) return {{"aspect", "4:3"}};
    return {};
}

Settings enhanced_style() { return {{"enhanced", "true"}, {"hd_profile", "xbrf"}, {"render_scale", "2"}, {"aspect", "widescreen"}}; }  // no bars beside the picture

Settings profile_style(const std::string& name) {
    if (name == "dos") return {{"enhanced", "false"}, {"aspect", "keep"}};
    return name == "hd" ? enhanced_style() : Settings{};
}

void use_profile(Settings style) { profile = std::move(style); }

void use_panel_style(Settings style) { panel = std::move(style); }

Settings handheld_pad() {
    const presentation::PadLayout* nintendo = presentation::find_pad_layout("nintendo");
    Settings pad;
    for (const auto& [key, names] : presentation::rows_of(*nintendo)) pad[key] = presentation::join_binding(names);
    return pad;
}

void use_pad_defaults(Settings pad) { pad_defaults = std::move(pad); }

std::string default_of(const std::string& key) {
    const auto found = pad_defaults.find(key);
    return found != pad_defaults.end() ? found->second : presentation::setting_default(key);
}

void keep_settings_file_as_it_is() { read_only = true; }

}  // namespace app
