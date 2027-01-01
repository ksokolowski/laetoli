// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "systems/pickup_trace.hpp"

#include <algorithm>

#include "core/word.hpp"
#include "systems/entities.hpp"

namespace systems {
namespace {

using core::as_signed;
using core::wrap16;
using namespace entity;

constexpr int kMovingPickups = 0x20;
constexpr std::uint16_t kBlink = 0x11;
constexpr std::uint16_t kDrawn = 0x2000;

bool in_margin(const core::PageScene* page, std::uint16_t record) {
    if (page == nullptr) return false;
    return std::any_of(page->ops.begin(), page->ops.end(), [record](const core::SceneOp& op) { return op.margin && op.slot == record; });
}

}  // namespace

std::string pickup_lines(const core::State& s, const core::PageScene* page, std::uint32_t step) {
    const core::Records& r = s.records;
    std::string out;
    for (int i = 0; i < kMovingPickups; ++i) {
        const auto p = static_cast<std::uint16_t>(kPickups + i * kStride);
        const std::uint16_t frame = r.w(wrap16(p + kFrame));
        if (frame == kNone) continue;
        out += "step=" + std::to_string(step) + " frame=" + std::to_string(s.frame_count) + " slot=" + std::to_string(i);
        out += " kind=" + std::to_string(frame & 0x1fff) + " x=" + std::to_string(as_signed(r.w(p))) + " y=" + std::to_string(as_signed(r.w(wrap16(p + kY))));
        out += " life=" + std::to_string(as_signed(r.w(wrap16(p + kAnim)))) + " blink=" + std::to_string(r.b(wrap16(p + kBlink)));
        out += " camera=" + std::to_string(s.camera_col) + "," + std::to_string(s.camera_row);
        out += " drawn=" + std::to_string((frame & kDrawn) != 0 ? 1 : 0) + " margin=" + std::to_string(in_margin(page, p) ? 1 : 0) + "\n";
    }
    return out;
}

}  // namespace systems
