// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "core/program_data.hpp"

namespace systems {

// The name of the file at a place in the music list, or empty if that place doesn't hold music. cs:0b7f's walk of ds:09e0.
std::string music_file_name(const core::ProgramData& program, int place);

// The game's sound: its own MOD player and mixer, as the card's interrupt runs them. It keeps the original's variables at their addresses,
// because the mixer writes some through the wrong index (cs:2219) and that's part of how the music sounds. Blocks equal the original's byte
// for byte; what the player hears can be rendered from the notes, pitches and volumes it records, which keeps every note where the original puts it.
class SoundPlayer {
public:
    static constexpr int kBlockBytes = 168;
    static constexpr int kVoices = 4;
    static constexpr double kRate = 1000000.0 / 119.0;  // the card's time constant, 0x89

    // What a voice did in one block: how many of the block's bytes it filled, and what it was playing. Its sample bytes per block byte
    // is advance, and started says a note began. The last three are hints the High path plays the music's effects by (sound_effects);
    // they're kept apart from the program's memory, so nothing the faithful path mixes or the gate compares changes.
    struct VoiceBlock {
        int count = 0;
        int instrument = 0;
        int volume = 0;
        double advance = 0.0;
        bool started = false;
        int period = 0;           // the voice's note's period, in the program's table; 0 before it's had one
        int effect = 0;           // its row's own effect, command over parameter; 0 on a row without one, as an effect lasts its row
        bool note_begins = false; // a note was read for it in this block, the row's first
    };
    struct Instrument {
        std::uint32_t start = 0;
        std::uint32_t length = 0;
        std::uint32_t loop_start = 0;
        std::uint32_t loop_length = 0;  // 0 if it doesn't loop
    };

    // left_in_memory is the file the title reads, as packed, which a first module's end can run into.
    SoundPlayer(const core::ProgramData& program, std::vector<std::uint8_t> samples, const std::vector<std::uint8_t>& left_in_memory);

    // cs:02cc. Nothing changes if that place is already playing, or in the attract demo.
    void start_music(int place, const std::vector<std::uint8_t>& module, bool in_demo);
    void start_effect(int sound);  // cs:02a9
    void toggle();                 // F3, cs:197a: the blocks stop, and the music waits
    bool on() const { return music_started_ && on_; }
    // cs:204d, past its hardware: the next block. False if nothing's mixed.
    bool mix_block();

    // The block just mixed.
    const std::uint8_t* block() const { return ds_.data() + word(kWriteBuffer); }
    const std::uint8_t* variables() const { return ds_.data() + kVariables; }
    const std::uint8_t* effect_words() const { return ds_.data() + kSoundPosition; }
    static constexpr int kVariablesBytes = 0x56;

    const VoiceBlock& voice(int v) const { return voices_[static_cast<std::size_t>(v)]; }
    // Which tick of its row, 0 and up: the row's first mixed block is 0. The high-quality renderer steps its effects by it.
    int row_tick() const;
    // The fourth voice while an effect is playing. The original freezes it in the block, but it keeps its state here, so the renderer can carry it on.
    // Read-only: it touches only what the renderer reads, never a byte the faithful path mixes or the gate compares.
    void peek_voice3();
    const std::vector<Instrument>& instruments() const { return instruments_; }
    const std::vector<std::uint8_t>& module_as_read() const { return raw_module_; }
    const std::vector<std::uint8_t>& samples_as_read() const { return raw_samples_; }
    // The effect in this block: where in the samples, how many bytes, and where it ends.
    std::uint32_t effect_position() const { return effect_from_; }
    int effect_count() const { return effect_count_; }
    std::uint32_t effect_start() const { return effect_start_; }
    std::uint32_t effect_end() const { return effect_end_; }

private:
    static constexpr std::uint16_t kVariables = 0xb84;
    static constexpr std::uint16_t kWriteBuffer = 0x10c5;
    static constexpr std::uint16_t kSoundPosition = 0x1004;

    std::uint16_t word(std::uint16_t at) const;
    void set_word(std::uint16_t at, std::uint16_t value);
    std::uint8_t module_byte(std::uint16_t segment, std::uint16_t offset) const;

    void read_module_header();
    void convert_patterns();
    void convert_module_samples(std::uint16_t first_segment);
    void music_tick();
    void music_rows();
    void music_note(std::uint16_t pattern, std::uint16_t row_at, std::uint16_t voice);
    void music_effect(std::uint16_t voice);
    void mix_effect();
    bool voice_active(std::uint16_t voice) const;
    void hint(std::uint16_t voice, VoiceBlock& out);
    void mix_channel(std::uint16_t voice);
    void ramp_down(std::uint16_t to, int count);
    void settle_voice(std::uint16_t voice, std::uint16_t si, std::uint16_t fraction);

    std::vector<std::uint8_t> ds_;
    std::vector<std::uint8_t> samples_;
    std::vector<std::uint8_t> raw_samples_;
    std::vector<std::uint8_t> module_;
    std::vector<std::uint8_t> raw_module_;
    std::vector<Instrument> instruments_;
    std::array<VoiceBlock, kVoices> voices_{};
    std::array<bool, kVoices> note_started_{};
    // What the High path reads of each voice's row, kept apart from the program's memory: the original leaves its effect word as it was
    // on an empty row, but an effect lasts only its own.
    std::array<std::uint16_t, kVoices> row_effect_{};
    std::array<bool, kVoices> row_note_{};
    std::array<std::uint16_t, 11> effect_starts_{};
    std::array<std::uint16_t, 11> effect_lengths_{};
    std::uint32_t effect_from_ = 0;
    int effect_count_ = 0;
    std::uint32_t effect_start_ = 0;
    std::uint32_t effect_end_ = 0;
    int place_ = -1;
    bool music_started_ = false;
    bool on_ = true;
};

}  // namespace systems
