// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "app/key_log.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <map>
#include <sstream>

#include "presentation/menu/menu_keys.hpp"

namespace app {
namespace {

// A number after "name": in a line this file wrote.
bool number_in(const std::string& line, const std::string& name, long& out) {
    const auto at = line.find("\"" + name + "\":");
    if (at == std::string::npos) return false;
    const char* from = line.c_str() + at + name.size() + 3;
    char* end = nullptr;
    out = std::strtol(from, &end, 10);
    return end != from;
}

std::string word_in(const std::string& line, const std::string& name) {
    const std::string start = "\"" + name + "\":\"";
    const auto at = line.find(start);
    if (at == std::string::npos) return {};
    const auto from = at + start.size();
    return line.substr(from, line.find('"', from) - from);
}

// "name":"1,2,3" in a line this file wrote, into `out`, and nothing for none. False on a word that isn't a number.
bool numbers_in(const std::string& line, const std::string& name, std::vector<int>& out) {
    out.clear();
    std::istringstream words(word_in(line, name));
    for (std::string number; std::getline(words, number, ',');) {
        char* end = nullptr;
        const long value = std::strtol(number.c_str(), &end, 10);
        if (end == number.c_str() || *end != '\0') return false;
        out.push_back(static_cast<int>(value));
    }
    return true;
}

// ,"name":"1,2,3", or nothing for none.
template <typename Number>
void write_numbers(std::ostream& out, const char* name, const std::vector<Number>& numbers) {
    if (numbers.empty()) return;
    out << ",\"" << name << "\":\"";
    for (std::size_t i = 0; i < numbers.size(); ++i) out << (i == 0 ? "" : ",") << numbers[i];
    out << '"';
}

// A page's line: the pass and its view. False if one of them isn't there.
bool page_in(const std::string& line, std::uint32_t step, std::vector<KeyLog::PageSpawn>& pages) {
    long left = 0, right = 0, up = 0, down = 0;
    if (!number_in(line, "left", left) || !number_in(line, "right", right) || !number_in(line, "up", up) || !number_in(line, "down", down)) return false;
    pages.push_back({step, {static_cast<int>(left), static_cast<int>(right), static_cast<int>(up), static_cast<int>(down)}});
    return true;
}

// The game's scan codes, as a script calls them.
int code_named(const std::string& word) {
    static const std::map<std::string, int> kCodes{{"esc", 0x01},  {"1", 0x02},    {"2", 0x03},    {"enter", 0x1c}, {"space", 0x39}, {"p", 0x19}, {"up", 0x48},
                                                   {"down", 0x50}, {"left", 0x4b}, {"right", 0x4d}, {"f1", 0x3b},    {"f2", 0x3c},    {"f4", 0x3e}, {"f5", 0x75}, {"f6", 0x6e}, {"f7", 0x7c}, {"f9", 0x6f}};
    const auto found = kCodes.find(word);
    if (found != kCodes.end()) return found->second;
    const auto same = [&](const presentation::PlacedKey& key) {  // any key, for typing in a menu
        const std::string name = key.name;
        return std::equal(name.begin(), name.end(), word.begin(), word.end(), [](char a, char b) { return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b)); });
    };
    const auto& keys = presentation::kPlacedKeys;
    const auto at = static_cast<std::size_t>(std::find_if(keys.begin(), keys.end(), same) - keys.begin());
    return at < keys.size() ? keys[at].code : -1;
}

}  // namespace

namespace {

// A key's word: down and up, or with + only down, or with - only up. # before a digit makes it the key.
struct KeyWord {
    int code = -1;
    bool down = true;
    bool up = true;
};

KeyWord key_word(const std::string& word) {
    KeyWord key;
    std::string name = word;
    if (name.size() > 1 && (name[0] == '+' || name[0] == '-')) {
        key.down = name[0] == '+';
        key.up = name[0] == '-';
        name.erase(0, 1);
    }
    if (name[0] == '#') name.erase(0, 1);
    key.code = code_named(name);
    return key;
}

bool is_a_wait(const std::string& word) { return word.find_first_not_of("0123456789") == std::string::npos; }

}  // namespace

bool KeyLog::from_script(const std::string& script) {
    constexpr std::uint8_t kRelease = 0x80;
    std::istringstream words(script);
    std::string word;
    std::uint32_t step = 0;
    events.clear();
    while (words >> word) {
        if (is_a_wait(word)) {
            step += static_cast<std::uint32_t>(std::strtoul(word.c_str(), nullptr, 10));
            continue;
        }
        const KeyWord key = key_word(word);
        if (key.code < 0) return false;
        if (key.down) events.push_back({step++, static_cast<std::uint8_t>(key.code)});
        if (key.up) events.push_back({step++, static_cast<std::uint8_t>(key.code | kRelease)});
    }
    return true;
}

bool KeyLog::save(const std::string& path) const {
    std::ofstream out(path, std::ios::binary);
    out << "{\"laetoli_keys\":1,\"level\":" << level << ",\"mode\":\"" << mode << "\",\"year\":" << year << ",\"cheats\":" << (cheats ? 1 : 0)
        << ",\"spawn\":" << (spawn_by_picture ? 1 : 0);
    write_numbers(out, "title", from_title);
    if (steps_in_frame_loop) out << ",\"steps\":\"loop\"";
    write_numbers(out, "machine_ticks", machine_ticks);
    out << "}\n";
    for (const Event& e : events) out << "{\"step\":" << e.step << ",\"code\":" << int{e.code} << "}\n";
    for (const PageSpawn& page : pages) {
        out << "{\"page\":" << page.step << ",\"left\":" << page.view.left << ",\"right\":" << page.view.right << ",\"up\":" << page.view.up
            << ",\"down\":" << page.view.down << "}\n";
    }
    return static_cast<bool>(out);
}

bool KeyLog::load(const std::string& path) {
    std::ifstream in(path);
    std::string line;
    long value = 0;
    if (!std::getline(in, line) || !number_in(line, "laetoli_keys", value)) return false;
    if (number_in(line, "level", value)) level = static_cast<int>(value);
    if (number_in(line, "year", value)) year = static_cast<int>(value);
    if (number_in(line, "cheats", value)) cheats = value != 0;
    if (number_in(line, "spawn", value)) spawn_by_picture = value != 0;
    mode = word_in(line, "mode");
    std::vector<int> ticks;
    if (!numbers_in(line, "title", from_title) || !numbers_in(line, "machine_ticks", ticks)) return false;
    machine_ticks.clear();
    for (const int t : ticks) machine_ticks.push_back(static_cast<std::uint16_t>(t));
    steps_in_frame_loop = word_in(line, "steps") == "loop";
    events.clear();
    pages.clear();
    while (std::getline(in, line)) {
        long page = 0;
        if (number_in(line, "page", page)) {
            if (!page_in(line, static_cast<std::uint32_t>(page), pages)) return false;
            continue;
        }
        long step = 0;
        long code = 0;
        if (!number_in(line, "step", step) || !number_in(line, "code", code)) return false;
        events.push_back({static_cast<std::uint32_t>(step), static_cast<std::uint8_t>(code)});
    }
    return true;
}

void KeyLog::record_page(std::uint32_t step, const core::SpawnView& view) {
    if (!pages.empty() && pages.back().step == step) {
        pages.back().view = view;
        return;
    }
    pages.push_back({step, view});
}

core::SpawnView KeyLog::page_view(std::uint32_t step) const {
    const auto found = std::find_if(pages.rbegin(), pages.rend(), [step](const PageSpawn& page) { return page.step == step; });
    return found != pages.rend() ? found->view : core::SpawnView{};
}

}  // namespace app
