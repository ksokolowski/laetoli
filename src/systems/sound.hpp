// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstdint>

#include "core/program_data.hpp"
#include "core/state.hpp"
#include "core/word.hpp"

namespace systems {

// cs:0282: a sample through the card, or the speaker's sweep.
inline void play_sound(core::State& s, const core::ProgramData& program, std::uint8_t sound) {
    if (s.sound_out) s.sound_out(sound);
    if (s.speaker_sound != 0) {
        s.sound_position = program.word(core::wrap16(0x1009 + sound * 4));
        s.sound_left = program.word(core::wrap16(0x100b + sound * 4));
    } else {
        s.sound_sweep = core::wrap16(0x1037 + 0xa * sound);
    }
}

}  // namespace systems
