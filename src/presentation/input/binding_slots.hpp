// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

namespace presentation {

using BindingList = std::vector<std::string>;

inline constexpr std::size_t kBindingSlots = 2;

// "Left, A" gives {"Left", "A"}. Empty entries are dropped, and at most two kept.
inline BindingList split_binding(const std::string& s) {
    BindingList out;
    std::size_t i = 0;
    while (i <= s.size() && out.size() < kBindingSlots) {
        std::size_t j = s.find(',', i);
        if (j == std::string::npos) j = s.size();
        std::string part = s.substr(i, j - i);
        const auto b = part.find_first_not_of(' ');
        const auto e = part.find_last_not_of(' ');
        part = b == std::string::npos ? std::string{} : part.substr(b, e - b + 1);
        if (!part.empty()) out.push_back(part);
        i = j + 1;
    }
    return out;
}

inline std::string join_binding(const BindingList& names) {
    std::string out;
    for (const std::string& name : names) out += (out.empty() ? "" : ",") + name;
    return out;
}

// split_binding, keeping only the names `valid` accepts.
template <class Valid>
BindingList valid_bindings(const std::string& s, Valid valid) {
    BindingList out = split_binding(s);
    out.erase(std::remove_if(out.begin(), out.end(), [&](const std::string& n) { return !valid(n); }), out.end());
    return out;
}

}  // namespace presentation
