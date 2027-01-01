// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include "systems/sound_effects.hpp"
#include "systems/sound_player.hpp"

namespace systems {

// What the player hears from each block SoundPlayer mixes. Nothing here feeds back into it, so the music keeps the original's notes and timing.
//   Hq: every voice read again from its full 8-bit sample through a windowed sinc, with the original's notes, pitches and volumes, loops that
//   join cleanly and clicks taken out, in stereo. Faithful: the original's 8.4 kHz block, held, as the card plays it.
class SoundRenderer {
public:
    enum class Quality { Hq, Faithful };

    SoundRenderer(int rate, Quality quality, float stereo_separation);

    // How loud, from 0 to 1, and how far apart. Faithful plays one mixed stream as the card did, so only the music's level moves it, and effects' with it.
    void set_levels(float music, float effects, float stereo_separation) {
        music_ = music;
        effects_ = effects;
        separation_ = stereo_separation;
    }
    // Adds the block's stereo frames to out.
    void render(const SoundPlayer& player, std::vector<float>& out);

private:
    struct Voice {
        double position = 0.0;
        int count = 0;
        float volume = 0.0f;
        float last = 0.0f;
        float tail = 0.0f;
        Tone tone;  // the music's effects on it, tick to tick
    };
    struct Source {
        const std::vector<std::uint8_t>* bytes = nullptr;
        std::uint32_t start = 0;
        std::uint32_t end = 0;
        std::uint32_t loop_start = 0;
        std::uint32_t loop_length = 0;
    };

    int frames_in_block();
    void render_hq(const SoundPlayer& player, std::vector<float>& out, int frames);
    static Source source_of(const SoundPlayer& player, const SoundPlayer::VoiceBlock& block, bool playing);
    void render_voice(const SoundPlayer& player, int v, float* out, int frames);
    void render_effect(const SoundPlayer& player, float* out, int frames);
    void render_faithful(const SoundPlayer& player, std::vector<float>& out, int frames);
    float sinc(const Source& source, double position) const;
    float next_sample(Voice& voice, float now, bool restart) const;

    static constexpr int kHalfTaps = 8;
    static constexpr int kPhases = 256;

    int rate_;
    Quality quality_;
    float separation_;
    float music_ = 1.0f;
    float effects_ = 1.0f;
    double owed_frames_ = 0.0;
    float tail_decay_;
    std::array<Voice, SoundPlayer::kVoices + 1> voices_{};
    std::vector<float> kernel_;
    std::array<float, 2> dc_stereo_in_{};
    std::array<float, 2> dc_stereo_out_{};
    float dc_in_ = 0.0f;
    float dc_out_ = 0.0f;
};

}  // namespace systems
