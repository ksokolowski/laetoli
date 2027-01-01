// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "systems/sound_effects.hpp"

#include <algorithm>
#include <array>
#include <cmath>

namespace systems {
namespace {

constexpr int kArpeggio = 0x0, kSlideUp = 0x1, kSlideDown = 0x2, kVibrato = 0x4, kTremolo = 0x7, kExtended = 0xe, kRetrigger = 0x9;
constexpr double kHighest = 113.0;  // ProTracker's periods run from 856, its lowest note, to 113
constexpr double kLowest = 856.0;
constexpr int kLoudest = 64;

// ProTracker's sine, half a wave over 32 steps, 255 at its top: 255 sin(pi i / 32), rounded down.
const std::array<int, 32>& sine() {
    static const std::array<int, 32> table = [] {
        std::array<int, 32> t{};
        for (std::size_t i = 0; i < t.size(); ++i) t[i] = static_cast<int>(std::floor(255.0 * std::sin(3.14159265358979323846 * static_cast<double>(i) / 32.0)));
        return t;
    }();
    return table;
}

// Where a wave is at `at`, 0 to 63, times `depth`, shifted down by `shift`: below the middle on its second half.
int wave(int at, int depth, int shift) {
    const int size = sine()[static_cast<std::size_t>(at & 31)] * depth >> shift;
    return (at & 32) != 0 ? -size : size;
}

void keep_nibbles(int param, int& speed, int& depth) {
    if ((param >> 4) != 0) speed = param >> 4;
    if ((param & 0xf) != 0) depth = param & 0xf;
}

}  // namespace

ToneTick tone_tick(Tone& tone, int effect, int tick, int period, int volume, bool new_note) {
    if (new_note || tone.period == 0.0) {
        tone.period = period;
        tone.vibrato_at = 0;
        tone.tremolo_at = 0;
    }
    ToneTick out;
    out.volume = std::clamp(volume, 0, kLoudest);
    if (period == 0 || tone.period == 0.0) return out;
    const int command = effect >> 8 & 0xf;
    const int param = effect & 0xff;
    double now = tone.period;
    switch (command) {
        case kArpeggio: {
            const int steps[] = {0, param >> 4, param & 0xf};
            if (param != 0) out.rate = std::pow(2.0, steps[tick % 3] / 12.0);
            break;
        }
        case kSlideUp:
            if (tick != 0) tone.period = std::max(tone.period - param, kHighest);
            now = tone.period;
            break;
        case kSlideDown:
            if (tick != 0) tone.period = std::min(tone.period + param, kLowest);
            now = tone.period;
            break;
        case kVibrato:
            keep_nibbles(param, tone.vibrato_speed, tone.vibrato_depth);
            if (tick != 0) {
                now += wave(tone.vibrato_at, tone.vibrato_depth, 7);
                tone.vibrato_at = (tone.vibrato_at + tone.vibrato_speed) & 63;
            }
            break;
        case kTremolo:
            keep_nibbles(param, tone.tremolo_speed, tone.tremolo_depth);
            if (tick != 0) {
                out.volume = std::clamp(volume + wave(tone.tremolo_at, tone.tremolo_depth, 6), 0, kLoudest);
                tone.tremolo_at = (tone.tremolo_at + tone.tremolo_speed) & 63;
            }
            break;
        case kExtended: {
            const int every = param & 0xf;
            out.restart = (param >> 4) == kRetrigger && every != 0 && tick != 0 && tick % every == 0;
            break;
        }
        default:
            break;
    }
    out.rate *= static_cast<double>(period) / now;
    return out;
}

}  // namespace systems
