// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "presentation/audio_output.hpp"

#include <SDL.h>

#include <algorithm>
#include <cstring>
#include <utility>

namespace presentation {

AudioOutput::AudioOutput(std::unique_ptr<systems::SoundPlayer> player, systems::SoundRenderer::Quality quality, float stereo_separation, bool on)
    : player_(std::move(player)), renderer_(std::make_unique<systems::SoundRenderer>(kWantedRate, quality, stereo_separation)), separation_(stereo_separation),
      quality_(quality) {
    if (on) open_device();
}

void AudioOutput::open_device() {
    if (SDL_InitSubSystem(SDL_INIT_AUDIO) != 0) return;
    SDL_AudioSpec want{};
    want.freq = kWantedRate;
    want.format = AUDIO_F32SYS;
    want.channels = 2;
    want.samples = 1024;
    want.callback = &AudioOutput::fill_callback;
    want.userdata = this;
    SDL_AudioSpec got{};
    device_ = SDL_OpenAudioDevice(nullptr, 0, &want, &got, SDL_AUDIO_ALLOW_FREQUENCY_CHANGE);
    if (device_ != 0 && got.freq < kLowestRate) {
        SDL_CloseAudioDevice(device_);
        device_ = SDL_OpenAudioDevice(nullptr, 0, &want, nullptr, 0);
        got.freq = kWantedRate;
    }
    if (device_ == 0) return;
    if (got.freq != rate_) {  // opened paused, so the callback isn't running yet
        const std::lock_guard<std::mutex> lock(mutex_);
        rate_ = got.freq;
        renderer_ = std::make_unique<systems::SoundRenderer>(rate_, quality_, separation_);
        renderer_->set_levels(music_, effects_, separation_);
    }
    SDL_PauseAudioDevice(device_, 0);
}

AudioOutput::~AudioOutput() {
    if (device_ != 0) SDL_CloseAudioDevice(device_);
}

void AudioOutput::fill_callback(void* self, std::uint8_t* stream, int bytes) {
    static_cast<AudioOutput*>(self)->fill(reinterpret_cast<float*>(stream), static_cast<std::size_t>(bytes) / sizeof(float));
}

void AudioOutput::fill(float* out, std::size_t samples) {
    const std::lock_guard<std::mutex> lock(mutex_);
    while (samples > 0) {
        if (waiting_from_ == waiting_.size()) {
            waiting_.clear();
            waiting_from_ = 0;
            if (!player_->mix_block()) break;
            renderer_->render(*player_, waiting_);
        }
        const std::size_t take = std::min(samples, waiting_.size() - waiting_from_);
        std::memcpy(out, waiting_.data() + waiting_from_, take * sizeof(float));
        out += take;
        samples -= take;
        waiting_from_ += take;
    }
    std::fill_n(out, samples, 0.0f);
}

void AudioOutput::start_music(int place, const std::vector<std::uint8_t>& module, bool in_demo) {
    const std::lock_guard<std::mutex> lock(mutex_);
    player_->start_music(place, module, in_demo);
}

void AudioOutput::start_effect(int sound) {
    const std::lock_guard<std::mutex> lock(mutex_);
    player_->start_effect(sound);
}

void AudioOutput::set_on(bool on) {
    if (on && device_ == 0) open_device();
    if (device_ != 0) SDL_PauseAudioDevice(device_, on ? 0 : 1);
}

void AudioOutput::set_quality(systems::SoundRenderer::Quality quality) {
    const std::lock_guard<std::mutex> lock(mutex_);
    quality_ = quality;
    renderer_ = std::make_unique<systems::SoundRenderer>(rate_, quality, separation_);
    renderer_->set_levels(music_, effects_, separation_);
}

void AudioOutput::set_levels(float music, float effects, float stereo_separation) {
    const std::lock_guard<std::mutex> lock(mutex_);
    music_ = music;
    effects_ = effects;
    separation_ = stereo_separation;
    renderer_->set_levels(music, effects, stereo_separation);
}

void AudioOutput::toggle() {
    const std::lock_guard<std::mutex> lock(mutex_);
    player_->toggle();
}

}  // namespace presentation
