// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "presentation/kept_budget.hpp"

#include <algorithm>
#include <cstdlib>
#include <fstream>
#include <string>

namespace presentation {
namespace {

constexpr std::size_t kMegabyte = std::size_t{1024} * 1024;
constexpr std::size_t kLeast = 24 * kMegabyte;
constexpr std::size_t kMost = 96 * kMegabyte;

// Linux's own count of what a new program can have without swapping: 0 anywhere else.
std::size_t free_bytes() {
    std::ifstream info("/proc/meminfo");
    std::string name;
    std::size_t kilobytes = 0;
    std::string unit;
    while (info >> name >> kilobytes) {
        if (name == "MemAvailable:") return kilobytes * 1024;
        std::getline(info, unit);
    }
    return 0;
}

}  // namespace

std::size_t kept_budget_of(std::size_t free_bytes) {
    constexpr std::size_t kShare = 4;
    return free_bytes == 0 ? kMost : std::clamp(free_bytes / kShare, kLeast, kMost);
}

std::size_t kept_budget() {
    if (const char* forced = std::getenv("LAETOLI_KEPT_MB"); forced != nullptr && *forced != '\0') {
        const long megabytes = std::strtol(forced, nullptr, 10);
        if (megabytes > 0) return static_cast<std::size_t>(megabytes) * kMegabyte;
    }
    static const std::size_t budget = kept_budget_of(free_bytes());
    return budget;
}

}  // namespace presentation
