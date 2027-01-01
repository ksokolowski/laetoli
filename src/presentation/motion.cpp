// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "presentation/motion.hpp"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <optional>

namespace presentation {
namespace {

using Seen = SpriteMoves::Seen;
using Move = SpriteMoves::Move;
using Records = std::map<std::uint16_t, Seen>;

int scaled(double at, int scale) { return static_cast<int>(std::lround(at * scale)); }

double between(int from, int to, double t) { return from + (to - from) * t; }

int farthest(int dx, int dy) { return std::max(std::abs(dx), std::abs(dy)); }

int farthest(Move by) { return farthest(by.first, by.second); }

Seen seen_on(const systems::LayerSprite& s, const systems::SceneLayers& page) {
    const std::uint32_t look = static_cast<std::uint32_t>(s.frame) << 1 | (s.flipped ? 1U : 0U);
    if (!s.in_world) return {false, s.left, s.top, s.left, s.top, look};
    return {true, s.world_x, s.world_y, s.left + page.view_x, s.top + page.view_y, look};
}

// The records drawn once on a page, and where.
Records records_on(const systems::SceneLayers& page) {
    Records out;
    std::map<std::uint16_t, int> times;
    for (const systems::LayerSprite& s : page.sprites) {
        if (s.slot == 0xffff) continue;
        ++times[s.slot];
        out[s.slot] = seen_on(s, page);
    }
    for (const auto& [slot, n] : times) {
        if (n > 1) out.erase(slot);  // which is which isn't known
    }
    return out;
}

// How far a sprite moved, if not too far to follow. With the same frame its record and corner moved alike. A new frame is animation in
// place, so the smaller is the move: the level 1 tiger's record moves a pixel while its corner jumps by the frame's width; the level 3
// boss's record jumps with its frame (the program places it so) while its corner stays.
std::optional<Move> moved(const Seen& was, const Seen& now) {
    if (was.in_world != now.in_world) return std::nullopt;
    const Move record{now.record_x - was.record_x, now.record_y - was.record_y};
    const Move corner{now.corner_x - was.corner_x, now.corner_y - was.corner_y};
    const Move by = farthest(record) <= farthest(corner) ? record : corner;
    if (farthest(by) > kFarthestMove) return std::nullopt;
    return by;
}

// Whether a sprite that moved `by` to `now` is nearer where one of `earlier` had its record than where the last page did.
bool taking_turns(const Seen& now, Move by, const std::deque<Records>& earlier, std::uint16_t slot) {
    for (std::size_t k = 1; k < earlier.size(); ++k) {
        const auto was = earlier[k].find(slot);
        if (was == earlier[k].end() || was->second.in_world != now.in_world) continue;
        const int record = farthest(now.record_x - was->second.record_x, now.record_y - was->second.record_y);
        const int corner = farthest(now.corner_x - was->second.corner_x, now.corner_y - was->second.corner_y);
        if (std::min(record, corner) < farthest(by)) return true;
    }
    return false;
}

}  // namespace

void SpriteMoves::start(const systems::SceneLayers& page) {
    pages_.assign(1, records_on(page));
    shown_.clear();
}

void SpriteMoves::next(const systems::SceneLayers& page) {
    if (pages_.empty()) return start(page);
    Records now = records_on(page);
    std::map<std::uint16_t, Move> shown;
    for (const auto& [slot, seen] : now) {
        const auto was = pages_.front().find(slot);
        const auto by = was != pages_.front().end() ? moved(was->second, seen) : std::nullopt;
        if (!by || taking_turns(seen, *by, pages_, slot)) continue;
        // A new pose: a new frame far off, from standing or near it, as it was shown. The level 3 boss's part holds a place 4 pages,
        // wobbling a pixel, then shows another frame 45 pixels away; the player's club, frame 60 30 pixels from 59. A thrown thing
        // that turns as it flies was shown moving at least half as far already, and moves on.
        const auto before = shown_.find(slot);
        if (seen.look != was->second.look && farthest(*by) > kPoseJump && (before == shown_.end() || 2 * farthest(before->second) < farthest(*by))) continue;
        shown[slot] = *by;
    }
    pages_.push_front(std::move(now));
    pages_.resize(std::min(pages_.size(), 1 + kEarlierPages));
    shown_ = std::move(shown);
}

Placement placed(const systems::SceneLayers& page, int scale) { return placed_between(page, page, 1.0, scale, SpriteMoves{}); }

Placement placed_between(const systems::SceneLayers& from, const systems::SceneLayers& to, double t, int scale, const SpriteMoves& moves) {
    Placement at;
    at.view_x = scaled(between(from.view_x, to.view_x, t), scale);
    at.view_y = scaled(between(from.view_y, to.view_y, t), scale);
    at.origin_x = scaled(between(from.view_x + from.pan_x, to.view_x + to.pan_x, t), scale);
    at.origin_y = scaled(between(from.view_y + from.pan_y, to.view_y + to.pan_y, t), scale);
    const auto place = [&](double world_x, double world_y) { return std::make_pair(scaled(world_x, scale) - at.view_x, scaled(world_y, scale) - at.view_y); };
    at.sprites.reserve(to.sprites.size());
    at.fronts.reserve(to.fronts.size());
    for (const systems::LayerSprite& s : to.sprites) {
        // Where the next page has it, less what's still to come of its move.
        const auto by = moves.shown().find(s.slot);
        const double behind_x = by != moves.shown().end() ? -by->second.first * (1.0 - t) : 0.0;
        const double behind_y = by != moves.shown().end() ? -by->second.second * (1.0 - t) : 0.0;
        if (s.in_world) {
            at.sprites.push_back(place(s.left + to.view_x + behind_x, s.top + to.view_y + behind_y));
        } else {
            at.sprites.push_back({scaled(s.left + behind_x, scale), scaled(s.top + behind_y, scale)});
        }
    }
    for (const systems::LayerFront& f : to.fronts) at.fronts.push_back(place(f.x + to.view_x, f.y + to.view_y));
    at.pixels_x = scaled(to.view_x, scale) - at.view_x;
    at.pixels_y = scaled(to.view_y, scale) - at.view_y;
    return at;
}

bool follows(const systems::SceneLayers& from, const systems::SceneLayers& to) {
    return farthest(to.view_x - from.view_x, to.view_y - from.view_y) <= kFarthestMove;
}

void add_tiles_from(const systems::SceneLayers& from, systems::SceneLayers& to) {
    for (const auto& [where, tile] : from.tiles) to.tiles.emplace(where, tile);
}

}  // namespace presentation
