// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "systems/sound_render.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace systems {
namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kKaiserBeta = 9.0;
constexpr float kVoiceGain = 0.3f;
constexpr double kClickSeconds = 0.002;
constexpr float kLimitFrom = 0.8f;
constexpr float kDcKeep = 0.997f;

double bessel_i0(double x) {
    double sum = 1.0;
    double term = 1.0;
    for (int k = 1; k < 32; ++k) {
        term *= (x / (2.0 * k)) * (x / (2.0 * k));
        sum += term;
    }
    return sum;
}

// Linear to 0.8, then rounding off below 1, so a loud moment doesn't clip.
float limit(float x) {
    const float size = std::fabs(x);
    if (size <= kLimitFrom) return x;
    const float over = (size - kLimitFrom) / (1.0f - kLimitFrom);
    const float shaped = kLimitFrom + (1.0f - kLimitFrom) * std::tanh(over);
    return x < 0.0f ? -shaped : shaped;
}

float signed_byte(std::uint8_t b) { return static_cast<float>(static_cast<std::int8_t>(b)) / 128.0f; }

// signed_byte of each byte, read rather than worked out.
const std::array<float, 256>& signed_bytes() {
    static const std::array<float, 256> table = [] {
        std::array<float, 256> out{};
        for (std::size_t b = 0; b < out.size(); ++b) out[b] = signed_byte(static_cast<std::uint8_t>(b));
        return out;
    }();
    return table;
}

// A sample's place past what an int holds, which none reaches. Kept out of line: inlined, the compiler sees both ways give the same
// number and makes every place an int64 conversion, a library call on armhf, where one to an int is an instruction.
[[gnu::noinline]] std::int64_t wide(double whole) { return static_cast<std::int64_t>(whole); }

}  // namespace

SoundRenderer::SoundRenderer(int rate, Quality quality, float stereo_separation)
    : rate_(rate), quality_(quality), separation_(stereo_separation), tail_decay_(static_cast<float>(std::exp(-1.0 / (kClickSeconds * rate)))) {
    // A low-pass at the source's own Nyquist, read at the fraction between its samples. No source here is above 32 kHz, so it never has to
    // narrow for a 48 kHz output.
    kernel_.resize(static_cast<std::size_t>(kPhases + 1) * kHalfTaps * 2);
    const double norm = bessel_i0(kKaiserBeta);
    for (int phase = 0; phase <= kPhases; ++phase) {
        const double f = static_cast<double>(phase) / kPhases;
        double total = 0.0;
        const std::size_t row = static_cast<std::size_t>(phase) * kHalfTaps * 2;
        for (int tap = 0; tap < kHalfTaps * 2; ++tap) {
            const double x = (tap - kHalfTaps + 1) - f;
            const double window = std::fabs(x) >= kHalfTaps ? 0.0 : bessel_i0(kKaiserBeta * std::sqrt(1.0 - (x / kHalfTaps) * (x / kHalfTaps))) / norm;
            const double value = (std::fabs(x) < 1e-9 ? 1.0 : std::sin(kPi * x) / (kPi * x)) * window;
            kernel_[row + static_cast<std::size_t>(tap)] = static_cast<float>(value);
            total += value;
        }
        for (int tap = 0; tap < kHalfTaps * 2; ++tap) kernel_[row + static_cast<std::size_t>(tap)] /= static_cast<float>(total);
    }
}

int SoundRenderer::frames_in_block() {
    owed_frames_ += SoundPlayer::kBlockBytes * rate_ / SoundPlayer::kRate;
    const int frames = static_cast<int>(owed_frames_);
    owed_frames_ -= frames;
    return frames;
}

void SoundRenderer::render(const SoundPlayer& player, std::vector<float>& out) {
    const int frames = frames_in_block();
    if (quality_ == Quality::Faithful) {
        render_faithful(player, out, frames);
    } else {
        render_hq(player, out, frames);
    }
}

void SoundRenderer::render_faithful(const SoundPlayer& player, std::vector<float>& out, int frames) {
    const std::uint8_t* block = player.block();
    for (int i = 0; i < frames; ++i) {
        const int byte = i * SoundPlayer::kBlockBytes / frames;
        const float in = static_cast<float>(block[byte]) / 128.0f;
        dc_out_ = in - dc_in_ + kDcKeep * dc_out_;
        dc_in_ = in;
        const float sample = limit(music_ * dc_out_);
        out.push_back(sample);
        out.push_back(sample);
    }
}

float SoundRenderer::sinc(const Source& source, double position) const {
    const double whole = std::floor(position);
    const auto phase = static_cast<std::size_t>((position - whole) * kPhases);
    const float* taps = kernel_.data() + phase * kHalfTaps * 2;
    const std::int64_t at = std::fabs(whole) < 2147483648.0 ? std::int64_t{static_cast<std::int32_t>(whole)} : wide(whole);
    const std::int64_t first = at - kHalfTaps + 1;
    const std::int64_t last = first + std::int64_t{kHalfTaps} * 2 - 1;
    const std::int64_t end = source.loop_length != 0 ? std::int64_t{source.loop_start} + source.loop_length : source.end;
    float sum = 0.0f;
    // Every tap inside the sample, none past its end or its loop's: the same products in the same order, without asking each.
    if (first >= source.start && last < end && static_cast<std::size_t>(last) < source.bytes->size()) {
        const std::uint8_t* bytes = source.bytes->data() + first;
        const std::array<float, 256>& value = signed_bytes();
        for (int tap = 0; tap < kHalfTaps * 2; ++tap) sum += taps[tap] * value[bytes[tap]];
        return sum;
    }
    for (int tap = 0; tap < kHalfTaps * 2; ++tap) {
        std::int64_t at = first + tap;
        if (at < source.start) continue;
        if (source.loop_length != 0 && at >= source.loop_start + source.loop_length) {
            at = source.loop_start + (at - source.loop_start) % source.loop_length;
        } else if (source.loop_length == 0 && at >= source.end) {
            continue;
        }
        if (static_cast<std::size_t>(at) < source.bytes->size()) sum += taps[tap] * signed_byte((*source.bytes)[static_cast<std::size_t>(at)]);
    }
    return sum;
}

// A sudden change of what a voice plays leaves a step, which is a click. The step decays quickly on top of the new sound.
float SoundRenderer::next_sample(Voice& voice, float now, bool restart) const {
    if (restart) voice.tail = voice.last - now;
    voice.tail *= tail_decay_;
    voice.last = now + voice.tail;
    return voice.last;
}

SoundRenderer::Source SoundRenderer::source_of(const SoundPlayer& player, const SoundPlayer::VoiceBlock& block, bool playing) {
    if (!playing) return {&player.module_as_read(), 0, 0, 0, 0};
    const SoundPlayer::Instrument& instrument = player.instruments()[static_cast<std::size_t>(block.instrument)];
    return {&player.module_as_read(), instrument.start, instrument.start + instrument.length, instrument.loop_start, instrument.loop_length};
}

void SoundRenderer::render_voice(const SoundPlayer& player, int v, float* out, int frames) {
    const SoundPlayer::VoiceBlock& block = player.voice(v);
    Voice& voice = voices_[static_cast<std::size_t>(v)];
    const float offset = ((v == 0 || v == 3) ? -1.0f : 1.0f) * separation_;  // an Amiga's left, right, right, left
    const bool playing = block.count > 0 && static_cast<std::size_t>(block.instrument) < player.instruments().size();
    const Source source = source_of(player, block, playing);
    // The music's effects the original leaves out, as the module asks for them (sound_effects).
    const ToneTick tone = tone_tick(voice.tone, block.effect, player.row_tick(), block.period, block.volume, block.note_begins);
    const float target = static_cast<float>(tone.volume) / 64.0f;
    bool step = playing != (voice.count > 0);
    if (playing && (block.started || tone.restart)) {
        voice.position = source.start;
        voice.volume = target;
        step = true;
    }
    const int ends_at = playing && block.count < SoundPlayer::kBlockBytes ? block.count * frames / SoundPlayer::kBlockBytes : -1;
    const double per_frame = block.advance * tone.rate * SoundPlayer::kBlockBytes / frames;
    for (int i = 0; i < frames; ++i) {
        float now = 0.0f;
        if (playing && (ends_at < 0 || i < ends_at)) {
            const float volume = voice.volume + (target - voice.volume) * static_cast<float>(i) / static_cast<float>(frames);
            now = volume * sinc(source, voice.position);
            voice.position += per_frame;
            if (source.loop_length != 0 && voice.position >= source.loop_start + source.loop_length) voice.position -= source.loop_length;
        }
        const float sample = next_sample(voice, now, step || i == ends_at);
        step = false;
        out[static_cast<std::ptrdiff_t>(i) * 2] += music_ * kVoiceGain * (1.0f - offset) * sample;
        out[static_cast<std::ptrdiff_t>(i) * 2 + 1] += music_ * kVoiceGain * (1.0f + offset) * sample;
    }
    voice.volume = target;
    voice.count = block.count;
}

void SoundRenderer::render_effect(const SoundPlayer& player, float* out, int frames) {
    Voice& effect = voices_[SoundPlayer::kVoices];
    const Source source{&player.samples_as_read(), player.effect_start(), player.effect_end(), 0, 0};
    const int count = player.effect_count();
    const std::uint32_t begins = player.effect_position();
    bool step = count > 0 ? (effect.count == 0 || begins != effect.position) : effect.count > 0;
    for (int i = 0; i < frames; ++i) {
        const double t = static_cast<double>(i) * SoundPlayer::kBlockBytes / frames;
        const float now = t < count ? sinc(source, begins + t) : 0.0f;
        const float sample = next_sample(effect, now, step);
        step = false;
        out[static_cast<std::ptrdiff_t>(i) * 2] += effects_ * kVoiceGain * sample;
        out[static_cast<std::ptrdiff_t>(i) * 2 + 1] += effects_ * kVoiceGain * sample;
    }
    effect.count = count;
    effect.position = begins + static_cast<double>(count);
}

void SoundRenderer::render_hq(const SoundPlayer& player, std::vector<float>& out, int frames) {
    const std::size_t from = out.size();
    out.resize(from + static_cast<std::size_t>(frames) * 2);
    float* block = out.data() + from;
    for (int v = 0; v < SoundPlayer::kVoices; ++v) render_voice(player, v, block, frames);
    render_effect(player, block, frames);
    for (std::size_t i = from; i < out.size(); ++i) {
        // A long loop can sit off centre, so each channel loses its DC first.
        float& in = dc_stereo_in_[(i - from) % 2];
        float& held = dc_stereo_out_[(i - from) % 2];
        held = out[i] - in + kDcKeep * held;
        in = out[i];
        out[i] = limit(held);
    }
}

}  // namespace systems
