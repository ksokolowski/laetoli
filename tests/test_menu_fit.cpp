// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include <algorithm>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include "doctest.h"
#include "presentation/hd_text.hpp"
#include "presentation/menu/menu.hpp"
#include "presentation/menu/menu_data.hpp"
#include "presentation/menu/menu_draw.hpp"

using namespace presentation;

namespace {

constexpr int kLeastGap = 6;  // between a label and its value, and between two values, in the game's pixels

// The longest a readout can say, as the game menu fills them: a line of About, a change, the report's folder cut to 36, the
// settings file on a handheld (which isn't cut), the sound, and what the picture runs.
std::string longest_said(const std::string& key) {
    if (key.rfind(kAboutPrefix, 0) == 0) return "Plays the game from your own copy.";
    if (key.rfind(kChangePrefix, 0) == 0) return "Enemies spawn: Wider (changes play)";
    if (key == kReportWhere) return "/storage/roms/ports/laetoli/data/laetoli/reports/20261111-182445_level1";
    if (key == kSettingsFile) return "/storage/roms/ports/laetoli/conf/laetoli/play.json";
    if (key == kSoundDevice) return "Didn't start";
    if (key == kPictureRuns) return "Scale3x (no 3x OmniScale)";
    if (key == kReportNotes) return "A note that runs on past what a row shows";
    return "Something";
}

// Each row at its widest: a choice's longest label, a binding's longest key names, a readout's longest line.
class Widest : public MenuValues {
public:
    explicit Widest(const MenuModel& model) {
        for (const auto& [name, screen] : model) {
            for (const MenuItem& item : screen.items) {
                if (item.key.empty()) continue;
                std::string& v = held_[item.key];
                if (!item.value_labels.empty()) {
                    std::size_t best = 0;
                    for (std::size_t i = 1; i < item.value_labels.size(); ++i) {
                        if (item.value_labels[i].size() > item.value_labels[best].size()) best = i;
                    }
                    v = item.values[best];
                } else if (item.type == ItemType::Binding) {
                    v = item.key.rfind("pad_", 0) == 0 ? "back,rightshoulder" : "Keypad Enter,Right Shift";
                } else if (item.type == ItemType::Slider) {
                    v = "100";
                } else if (item.type == ItemType::Toggle) {
                    v = "0";
                } else {
                    v = longest_said(item.key);
                }
            }
        }
    }
    std::string get(const std::string& key) override { return held_[key]; }
    void set(const std::string& key, const std::string& value) override { held_[key] = value; }
    bool set_binding(const std::string&, std::size_t, const std::string&) override { return true; }
    std::string binding_label(const std::string& key, const std::string& name) override { return key.rfind("pad_", 0) == 0 ? "Select" : name; }

private:
    std::map<std::string, std::string> held_;
};

struct Face {
    const char* name;
    MenuText text;
    int scale;
};

// Every screen, at every cursor so each part of a long one is shown; what doesn't fit, said.
std::vector<std::string> misfits(const Face& face) {
    std::vector<std::string> found;
    const MenuModel& model = built_in_menus();
    Widest values(model);
    Canvas canvas(MenuCanvas::kWidth, MenuCanvas::kHeight, face.scale);
    for (const auto& entry : model) {
        const std::string& name = entry.first;
        const MenuScreen& screen = entry.second;
        Menu menu(model, values);
        menu.open(name);
        const int rows = static_cast<int>(screen.items.size());
        for (int step = 0; step < rows; ++step, menu.move(1)) {
            const MenuSpans s = menu_spans(canvas, face.text, menu);
            const auto say = [&](const std::string& row, const std::string& what) {
                const std::string line = std::string(face.name) + " " + name + " \"" + row + "\": " + what;
                if (std::find(found.begin(), found.end(), line) == found.end()) found.push_back(line);
            };
            if (s.slab.left < 0 || s.slab.right > MenuCanvas::kWidth) say("", "the slab is past the picture");
            if (s.header.left < s.slab.left || s.header.right > s.slab.right) say(screen.header, "the header is past the slab");
            for (const RowSpans& r : s.rows) {
                const int inside = s.slab.right - 4;
                if (r.label.right > inside && r.value.empty() && r.value2.empty()) say(r.label_text, "the line is past the slab by " + std::to_string(r.label.right - inside));
                if (!r.value.empty() && r.label.right + kLeastGap > r.value.left) say(r.label_text, "the label meets its value, " + std::to_string(r.value.left - r.label.right) + " apart");
                if (!r.value2.empty()) {
                    const int before = r.value.empty() ? r.label.right : r.value.right;
                    if (before + kLeastGap > r.value2.left) say(r.label_text, std::string(r.value.empty() ? "the label" : "the first slot") + " meets the last, " + std::to_string(r.value2.left - before) + " apart");
                    if (r.value2.right > inside) say(r.label_text, "the value is past the slab");
                }
            }
        }
    }
    return found;
}

std::string bundled(const char* file) { return find_font("", file); }

}  // namespace

TEST_CASE("menu fit: every row of every screen, at its widest, in the game's font and the HD faces") {
    std::vector<Face> faces;
    faces.push_back({"bitmap", {}, 1});
    HdText regular, bold;
    REQUIRE(regular.load(bundled("Goldman-Regular.ttf")));
    REQUIRE(bold.load(bundled("Goldman-Bold.ttf")));
    for (const int scale : {2, 3, 4, 6}) {
        MenuText text;
        text.body.hd = &regular;
        text.body.scale = scale;
        text.body.cap_px = 13 * scale / 2;
        text.body.top_px = 2 * scale;
        text.header = text.body;
        text.header.hd = &bold;
        faces.push_back({scale == 2 ? "hd2" : scale == 3 ? "hd3" : scale == 4 ? "hd4" : "hd6", text, scale});
    }
    std::vector<std::string> all;
    for (const Face& face : faces) {
        for (const std::string& line : misfits(face)) all.push_back(line);
    }
    for (const std::string& line : all) std::printf("menu fit: %s\n", line.c_str());
    CHECK(all.empty());
}
