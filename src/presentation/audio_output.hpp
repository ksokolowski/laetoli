// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>

#include "systems/sound_player.hpp"
#include "systems/sound_render.hpp"

namespace presentation {

// The sound device, which asks the player for blocks as it needs them. The game only ever sends it starts, so its frames never depend on it.
class AudioOutput {
public:
    // With on false, the device isn't opened till it's asked for. Music still starts, so it's there then.
    AudioOutput(std::unique_ptr<systems::SoundPlayer> player, systems::SoundRenderer::Quality quality, float stereo_separation, bool on = true);
    ~AudioOutput();
    AudioOutput(const AudioOutput&) = delete;
    AudioOutput& operator=(const AudioOutput&) = delete;

    bool ok() const { return device_ != 0; }
    void start_music(int place, const std::vector<std::uint8_t>& module, bool in_demo);
    void start_effect(int sound);
    void toggle();
    // From Options, as they change.
    void set_on(bool on);
    void set_quality(systems::SoundRenderer::Quality quality);
    void set_levels(float music, float effects, float stereo_separation);

private:
    void open_device();
    static void fill_callback(void* self, std::uint8_t* stream, int bytes);
    void fill(float* out, std::size_t samples);

    // The rate asked for, and the device's own if it's another, so SDL needn't resample: never below 44.1 kHz, where the renderer's
    // filter, made for sources up to 32 kHz, would have to narrow.
    static constexpr int kWantedRate = 48000;
    static constexpr int kLowestRate = 44100;

    std::mutex mutex_;
    std::unique_ptr<systems::SoundPlayer> player_;
    std::unique_ptr<systems::SoundRenderer> renderer_;
    std::vector<float> waiting_;
    std::size_t waiting_from_ = 0;
    std::uint32_t device_ = 0;
    float music_ = 1.0f;
    float effects_ = 1.0f;
    float separation_ = 0.0f;
    int rate_ = kWantedRate;  // the renderer's
    systems::SoundRenderer::Quality quality_;
};

}  // namespace presentation
