// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <algorithm>
#include <string>
#include <vector>

namespace presentation {

// What Options has changed and nothing's yet been told to keep, as the net change for each key: one put back to where it began drops out.
class SettingsStage {
public:
    struct Change {
        std::string key;
        std::string label;
        std::string old_value;
        std::string new_value;
    };

    void stage(const std::string& key, const std::string& label, const std::string& old_value, const std::string& new_value) {
        const auto found = std::find_if(changes_.begin(), changes_.end(), [&](const Change& c) { return c.key == key; });
        if (found == changes_.end()) {
            if (old_value != new_value) changes_.push_back({key, label, old_value, new_value});
        } else if (found->old_value == new_value) {
            changes_.erase(found);
        } else {
            found->new_value = new_value;
        }
    }
    const std::string* value(const std::string& key) const {
        const auto found = std::find_if(changes_.begin(), changes_.end(), [&](const Change& c) { return c.key == key; });
        return found != changes_.end() ? &found->new_value : nullptr;
    }
    bool empty() const { return changes_.empty(); }
    void clear() { changes_.clear(); }
    const std::vector<Change>& changes() const { return changes_; }

private:
    std::vector<Change> changes_;
};

}  // namespace presentation
