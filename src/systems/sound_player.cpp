// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "systems/sound_player.hpp"

#include <algorithm>
#include <cstddef>
#include <utility>

namespace systems {
namespace {

constexpr std::uint16_t kMusicNames = 0x9e0;
constexpr std::uint16_t kEffectTable = 0x1009;
constexpr int kEffects = 11;
constexpr std::uint16_t kPeriods = 0xe75;
constexpr int kPeriodCount = 0x24;
constexpr std::uint16_t kSteps = 0xebb;
constexpr std::uint16_t kVolumeTable = 0x12c1;

constexpr std::uint16_t kSpeed = 0xb84;
constexpr std::uint16_t kCount = 0xb85;
constexpr std::uint16_t kOrder = 0xb86;
constexpr std::uint16_t kRow = 0xb88;
constexpr std::uint16_t kPosition = 0xb8a;
constexpr std::uint16_t kEnd = 0xb92;
constexpr std::uint16_t kInstrument = 0xb9a;
constexpr std::uint16_t kEffect = 0xba2;
constexpr std::uint16_t kNote = 0xbb2;
constexpr std::uint16_t kStep = 0xbaa;
constexpr std::uint16_t kVolume = 0xbba;
constexpr std::uint16_t kSlide = 0xbc2;
constexpr std::uint16_t kFraction = 0xbca;
constexpr std::uint16_t kSampleLength = 0xbd2;
constexpr std::uint16_t kSampleVolume = 0xbd4;
constexpr std::uint16_t kLoopStart = 0xbd6;
constexpr std::uint16_t kLoopLength = 0xbd8;
constexpr std::uint16_t kSampleOffset = 0xbda;
constexpr std::uint16_t kSampleSegment = 0xbdc;
constexpr std::uint16_t kOrderCount = 0xdc2;
constexpr std::uint16_t kPatternCount = 0xdc3;
constexpr std::uint16_t kInstrumentCount = 0xdc4;
constexpr std::uint16_t kPatternsAt = 0xdc5;
constexpr std::uint16_t kOrders = 0xdc7;
constexpr std::uint16_t kSoundLeft = 0x1006;
constexpr std::uint16_t kOtherBuffer = 0x10c1;
constexpr std::uint16_t kFirstBuffer = 0x10c9;
constexpr std::uint16_t kSecondBuffer = 0x1171;

constexpr int kProgramReadEnd = 0x2400;
constexpr std::size_t kModuleRoom = 0x20000;
constexpr std::size_t kLeftInMemoryAt = 0xfb1c;

constexpr std::uint16_t w16(int value) { return static_cast<std::uint16_t>(value); }

// What cs:1f3f and cs:03f8 do to a sample byte: 6 bits, from 0.
constexpr std::uint8_t six_bits(std::uint8_t b) { return static_cast<std::uint8_t>(static_cast<std::uint8_t>(b + 0x80) >> 2); }

std::uint16_t big_endian(const std::vector<std::uint8_t>& b, std::size_t at) { return at + 1 < b.size() ? static_cast<std::uint16_t>(b[at] << 8 | b[at + 1]) : std::uint16_t{0}; }

}  // namespace

std::string music_file_name(const core::ProgramData& program, int place) {
    std::uint16_t at = kMusicNames;
    for (int i = 0; i < place; ++i) {
        while (program.byte(at) != 0) ++at;
        ++at;
    }
    std::string name;
    for (; program.byte(at) != 0; ++at) name += static_cast<char>(program.byte(at));
    return name.size() > 4 && name.compare(name.size() - 4, 4, ".TRK") == 0 ? name : std::string();
}

SoundPlayer::SoundPlayer(const core::ProgramData& program, std::vector<std::uint8_t> samples, const std::vector<std::uint8_t>& left_in_memory)
    : ds_(0x10000), samples_(std::move(samples)), raw_samples_(samples_), module_(kModuleRoom) {
    std::copy_n(left_in_memory.begin(), std::min(left_in_memory.size(), kModuleRoom - kLeftInMemoryAt), module_.begin() + static_cast<std::ptrdiff_t>(kLeftInMemoryAt));
    // The tables, and what lies past the volume table, which an unconverted byte past a last sample can reach.
    for (int i = kPeriods; i < kProgramReadEnd; ++i) ds_[static_cast<std::size_t>(i)] = program.byte(w16(i));
    std::uint16_t sum = 0;
    for (int i = 0; i < kEffects; ++i) {
        const auto index = static_cast<std::size_t>(i);
        effect_starts_[index] = sum;
        effect_lengths_[index] = program.word(w16(kEffectTable + i * 4 + 2));
        sum = w16(sum + effect_lengths_[index]);
    }
    for (std::uint8_t& b : samples_) b = six_bits(b);
    for (int volume = 0; volume <= 0x40; ++volume) {
        for (int sample = 0; sample < 0x40; ++sample) ds_[w16(kVolumeTable + volume * 0x40 + sample)] = static_cast<std::uint8_t>(volume * sample >> 6);
    }
    set_word(kOtherBuffer, kFirstBuffer);
    set_word(kWriteBuffer, kSecondBuffer);
    set_word(kSoundPosition, 0xffff);
}

std::uint16_t SoundPlayer::word(std::uint16_t at) const { return static_cast<std::uint16_t>(ds_[at] | ds_[static_cast<std::uint16_t>(at + 1)] << 8); }

void SoundPlayer::set_word(std::uint16_t at, std::uint16_t value) {
    ds_[at] = static_cast<std::uint8_t>(value);
    ds_[static_cast<std::uint16_t>(at + 1)] = static_cast<std::uint8_t>(value >> 8);
}

std::uint8_t SoundPlayer::module_byte(std::uint16_t segment, std::uint16_t offset) const {
    const std::size_t at = static_cast<std::size_t>(segment) * 16 + offset;
    return at < module_.size() ? module_[at] : std::uint8_t{0};
}

void SoundPlayer::start_effect(int sound) {
    const auto index = static_cast<std::size_t>(sound);
    if (index >= effect_starts_.size()) return;
    set_word(kSoundPosition, effect_starts_[index]);
    set_word(kSoundLeft, effect_lengths_[index]);
    effect_start_ = effect_starts_[index];
    effect_end_ = effect_start_ + effect_lengths_[index];
}

void SoundPlayer::toggle() { on_ = !on_; }

void SoundPlayer::start_music(int place, const std::vector<std::uint8_t>& module, bool in_demo) {
    if (place == place_ || in_demo) return;
    place_ = place;
    // cs:1f23's fixed room: past a module's end it still holds what came before, and the mixer reads a little of that at a last sample's end.
    std::copy_n(module.begin(), std::min(module.size(), module_.size()), module_.begin());
    raw_module_ = module;
    read_module_header();
    music_started_ = true;
}

void SoundPlayer::read_module_header() {
    const bool has_31 = big_endian(module_, 0x438) == 0x4d2e && big_endian(module_, 0x43a) == 0x4b2e;
    const int count = has_31 ? 0x1f : 0xf;
    ds_[kInstrumentCount] = static_cast<std::uint8_t>(count);
    std::size_t at = 0x14;
    for (int i = 0; i < count; ++i, at += 0x1e) {
        const auto base = w16(i * 0x10);
        set_word(w16(kSampleLength + base), w16(big_endian(module_, at + 0x16) * 2));
        set_word(w16(kSampleVolume + base), big_endian(module_, at + 0x18));
        set_word(w16(kLoopStart + base), w16(big_endian(module_, at + 0x1a) * 2));
        set_word(w16(kLoopLength + base), w16(big_endian(module_, at + 0x1c) * 2));
    }
    ds_[kOrderCount] = at < module_.size() ? module_[at] : std::uint8_t{0};
    at += 2;
    for (std::size_t i = 0; i < 0x80; ++i) ds_[kOrders + i] = at + i < module_.size() ? module_[at + i] : std::uint8_t{0};
    at += 0x80;
    if (has_31) at += 4;
    set_word(kPatternsAt, static_cast<std::uint16_t>(at));
    int last_pattern = 0;
    for (int i = 0; i < ds_[kOrderCount]; ++i) last_pattern = std::max<int>(last_pattern, ds_[w16(kOrders + i)]);
    ds_[kPatternCount] = static_cast<std::uint8_t>(last_pattern + 1);
    convert_module_samples(w16(ds_[kPatternCount] * 0x40));
    convert_patterns();
    set_word(kOrder, 0);
    set_word(kRow, 0);
    ds_[kCount] = 1;
    ds_[kSpeed] = 6;
    for (int i = 0; i < 4; ++i) set_word(w16(kPosition + i * 2), 0xffff);
    for (int i = 0; i < 0x20; ++i) set_word(w16(kEnd + i * 2), 0);
}

// cs:03d3: where each sample lies, as a segment and an offset below 16, and its bytes to 6 bits.
void SoundPlayer::convert_module_samples(std::uint16_t first_segment) {
    std::uint16_t segment = first_segment;
    std::uint16_t offset = word(kPatternsAt);
    instruments_.clear();
    for (int i = 0; i < ds_[kInstrumentCount]; ++i) {
        const auto base = w16(i * 0x10);
        segment = w16(segment + (offset >> 4));
        offset &= 0xf;
        set_word(w16(kSampleOffset + base), offset);
        set_word(w16(kSampleSegment + base), segment);
        const std::uint16_t length = word(w16(kSampleLength + base));
        std::uint16_t place = offset;
        for (int n = 0; n < length; ++n, place = w16(place + 1)) {
            const std::size_t at = static_cast<std::size_t>(segment) * 16 + place;
            if (at < module_.size()) module_[at] = six_bits(module_[at]);
        }
        const std::uint32_t start = static_cast<std::uint32_t>(segment) * 16 + offset;
        const std::uint16_t loop_length = word(w16(kLoopLength + base));
        instruments_.push_back({start, length, start + word(w16(kLoopStart + base)), loop_length > 2 ? loop_length : std::uint32_t{0}});
        offset = w16(offset + length);
    }
}

// cs:0425: each note's period becomes its place in the table, counted from 1. A period not there gets the last place.
void SoundPlayer::convert_patterns() {
    std::size_t at = word(kPatternsAt);
    const int notes = ds_[kPatternCount] * 0x100;
    for (int n = 0; n < notes && at + 1 < module_.size(); ++n, at += 4) {
        const std::uint16_t raw = static_cast<std::uint16_t>(module_[at] | module_[at + 1] << 8);
        if (raw == 0) continue;
        const std::uint16_t period = static_cast<std::uint16_t>(((raw & 0xff) << 8 | raw >> 8) & 0xfff);
        std::uint16_t place = kPeriodCount;
        for (int i = 0; i < kPeriodCount; ++i) {
            if (word(w16(kPeriods + i * 2)) == period) {
                place = w16(i + 1);
                break;
            }
        }
        module_[at] = static_cast<std::uint8_t>(place);
        module_[at + 1] = 0;
    }
}

// cs:227c, once a block.
void SoundPlayer::music_tick() {
    for (std::uint16_t di = 0; di < 8; di = w16(di + 2)) {
        const std::uint16_t slide = word(w16(kSlide + di));
        if (slide == 0) continue;
        auto volume = static_cast<std::int16_t>(w16(slide + word(w16(kVolume + di))));
        if (volume < 0) volume = 0;
        if (volume > 0x40) volume = 0x40;
        set_word(w16(kVolume + di), static_cast<std::uint16_t>(volume));
    }
    ds_[kCount] = static_cast<std::uint8_t>(ds_[kCount] - 1);
    if (ds_[kCount] == 0) music_rows();
}

void SoundPlayer::music_rows() {
    ds_[kCount] = ds_[kSpeed];
    const std::uint16_t order = word(kOrder);
    const auto pattern = w16(ds_[static_cast<std::uint16_t>(order + kOrders)] * 0x40);
    const auto row_at = w16(word(kRow) * 0x10 + word(kPatternsAt));
    for (std::uint16_t v = 0; v < 8; v = w16(v + 2)) music_note(pattern, w16(row_at + v * 2), v);
    set_word(kRow, w16(word(kRow) + 1));
    if (word(kRow) != 0x40) return;
    std::uint16_t next = w16(word(kOrder) + 1);
    if (ds_[kOrderCount] < static_cast<std::uint8_t>(next)) next = 0;
    set_word(kOrder, next);
    set_word(kRow, 0);
}

// cs:2311, for one voice: its four bytes in the row.
void SoundPlayer::music_note(std::uint16_t pattern, std::uint16_t row_at, std::uint16_t voice) {
    set_word(w16(kSlide + voice), 0);
    const auto note_word = static_cast<std::uint16_t>(module_byte(pattern, row_at) | module_byte(pattern, w16(row_at + 1)) << 8);
    const auto high = module_byte(pattern, w16(row_at + 2));
    const auto low = module_byte(pattern, w16(row_at + 3));
    // The word's two bytes, swapped: the effect in the low 12 bits, and the instrument's low nibble above them.
    const auto effect = static_cast<std::uint16_t>((high & 0xf) << 8 | low);
    row_effect_[voice / 2u] = effect;
    row_note_[voice / 2u] = (note_word & 0x7fff) != 0;
    if (note_word == 0 && high == 0 && low == 0) return;
    int instrument = high >> 4 | (note_word >> 8 & 0x10);
    set_word(w16(kEffect + voice), effect);
    if (instrument != 0) {
        instrument -= 1;
        set_word(w16(kInstrument + voice), w16(instrument));
        const auto base = w16(instrument << 4);
        set_word(w16(kPosition + voice), 0);
        note_started_[voice / 2u] = true;
        set_word(w16(kEnd + voice), word(w16(kSampleLength + base)));
        set_word(w16(kVolume + voice), word(w16(kSampleVolume + base)));
        set_word(w16(kFraction + voice), 0);
    }
    const auto note = static_cast<std::uint16_t>(note_word & 0x7fff);
    if (note != 0) {
        set_word(w16(kNote + voice), note);
        set_word(w16(kStep + voice), word(w16(kSteps + note * 2)));
    }
    music_effect(voice);
}

// cs:2382 and its table at ds:0b64. Every other effect does nothing in this player.
void SoundPlayer::music_effect(std::uint16_t voice) {
    const std::uint16_t effect = word(w16(kEffect + voice));
    const auto value = static_cast<std::uint8_t>(effect);
    switch (effect >> 8) {
        case 0xa:
            if ((value >> 4) != 0) {
                set_word(w16(kSlide + voice), value >> 4);
            } else {
                set_word(w16(kSlide + voice), w16(-static_cast<int>(value)));
            }
            break;
        case 0xb:
            set_word(kOrder, value);
            set_word(kRow, 0xffff);
            break;
        case 0xc: {
            const auto wide = static_cast<std::uint16_t>(static_cast<std::int16_t>(static_cast<std::int8_t>(value)));
            set_word(w16(kVolume + voice), wide > 0x40 ? std::uint16_t{0x40} : wide);
            break;
        }
        case 0xd:
            set_word(kRow, static_cast<std::uint16_t>(static_cast<std::int16_t>(static_cast<std::int8_t>(value - 1))));
            set_word(kOrder, w16(word(kOrder) + 1));
            break;
        case 0xf:
            ds_[kSpeed] = value;
            break;
        default:
            break;
    }
}

// cs:20cf: what the effect leaves in the block. An odd count leaves its last byte as it was.
void SoundPlayer::mix_effect() {
    auto to = word(kWriteBuffer);
    auto left = word(kSoundLeft);
    int count = 0;
    effect_count_ = 0;
    if (left != 0) {
        count = std::min<int>(left, kBlockBytes);
        set_word(kSoundLeft, w16(left - count));
        auto from = word(kSoundPosition);
        effect_from_ = from;
        effect_count_ = count;
        for (int i = 0; i < count / 2 * 2; ++i, from = w16(from + 1), to = w16(to + 1)) ds_[to] = from < samples_.size() ? samples_[from] : std::uint8_t{0};
        set_word(kSoundPosition, from);
    }
    for (int i = 0; i < (kBlockBytes - count) / 2 * 2; ++i, to = w16(to + 1)) ds_[to] = 0;
}

// cs:222a: no loop, so down from what's in the block.
void SoundPlayer::ramp_down(std::uint16_t to, int count) {
    std::uint16_t ramp = ds_[w16(to - 1)];
    while (ramp != 0) {
        ds_[to] = static_cast<std::uint8_t>(ds_[to] + ramp);
        to = w16(to + 1);
        ramp = w16(ramp - 1);
        if (ramp == 0 || --count == 0) break;
    }
}

// cs:2239: where the voice got to. Past its end it's the loop's start, or silent.
void SoundPlayer::settle_voice(std::uint16_t voice, std::uint16_t si, std::uint16_t fraction) {
    set_word(w16(kFraction + voice), fraction);
    const auto base = w16(word(w16(kInstrument + voice)) << 4);
    si = w16(si - word(w16(kSampleOffset + base)));
    if (word(w16(kEnd + voice)) <= si) {
        const std::uint16_t loop = word(w16(kLoopLength + base));
        const std::uint16_t loop_start = word(w16(kLoopStart + base));
        si = 0xffff;
        if (loop > 2) {
            si = loop_start;
            set_word(w16(kEnd + voice), w16(loop + loop_start));
        }
    }
    set_word(w16(kPosition + voice), si);
}

// Is this voice playing a note: has the original set its position, rather than it reading back the end-of-scale marker?
bool SoundPlayer::voice_active(std::uint16_t voice) const {
    return word(w16(kPosition + voice)) != 0xffff;
}

// cs:218f.
void SoundPlayer::mix_channel(std::uint16_t voice) {
    VoiceBlock& out = voices_[voice / 2u];
    out.count = 0;
    hint(voice, out);
    const std::uint16_t started = word(w16(kPosition + voice));
    if (!voice_active(voice)) return;
    const auto base = w16(word(w16(kInstrument + voice)) << 4);
    out.instrument = word(w16(kInstrument + voice));
    out.volume = word(w16(kVolume + voice));
    out.advance = 1.0 + static_cast<std::int16_t>(word(w16(kStep + voice))) / 256.0;
    out.started = note_started_[voice / 2u];
    note_started_[voice / 2u] = false;
    const std::uint16_t segment = word(w16(kSampleSegment + base));
    auto si = w16(word(w16(kSampleOffset + base)) + started);
    const auto end = w16(si + word(w16(kEnd + voice)) - started);
    const auto table = w16((word(w16(kVolume + voice)) << 6) + kVolumeTable);
    std::uint16_t fraction = word(w16(kFraction + voice));
    auto to = word(kWriteBuffer);
    int count = kBlockBytes;
    while (count > 0) {
        out.count = std::min(out.count + 1, kBlockBytes);
        ds_[to] = static_cast<std::uint8_t>(ds_[to] + ds_[w16(table + module_byte(segment, si))]);
        to = w16(to + 1);
        fraction = w16(fraction + word(w16(kStep + voice)));
        si = w16(si + 1 + static_cast<std::int8_t>(fraction >> 8));
        fraction &= 0xff;
        if (si <= end) {
            --count;
            continue;
        }
        // cs:21fd: past the end. It re-reads the instrument and writes the loop's end through it, not through the voice, and takes no count.
        const auto current = w16(word(w16(kInstrument + voice)) << 4);
        if (word(w16(kLoopLength + current)) <= 2) {
            ramp_down(to, count);
            break;
        }
        si = word(w16(kLoopStart + current));
        set_word(w16(kEnd + current), w16(word(w16(kLoopLength + current)) + si));
    }
    settle_voice(voice, si, fraction);
}

bool SoundPlayer::mix_block() {
    if (!on()) return false;
    const std::uint16_t other = word(kOtherBuffer);
    set_word(kOtherBuffer, word(kWriteBuffer));
    set_word(kWriteBuffer, other);
    music_tick();
    mix_effect();
    mix_channel(0);
    mix_channel(2);
    mix_channel(4);
    if (word(kSoundLeft) == 0) mix_channel(6);
    else peek_voice3();  // an effect takes the block's fourth voice; the renderer carries the music's fourth on under it
    return true;
}

int SoundPlayer::row_tick() const {
    return static_cast<int>(ds_[kSpeed]) - static_cast<int>(ds_[kCount]);
}

// The block holds the effect, not the music's fourth voice, so this only reads where that voice stands. It writes the renderer's
// voice record and nothing the faithful path mixes or the gate compares, so the original's bytes are untouched.
void SoundPlayer::peek_voice3() {
    VoiceBlock& out = voices_[3];
    out.count = 0;
    out.started = false;
    hint(6, out);
    if (!voice_active(6)) return;
    out.count = kBlockBytes;  // it would have played the whole block, so the renderer keeps it going
    out.instrument = word(w16(kInstrument + 6));
    out.volume = word(w16(kVolume + 6));
    out.advance = 1.0 + static_cast<std::int16_t>(word(w16(kStep + 6))) / 256.0;
    out.started = note_started_[3];
    note_started_[3] = false;
}

// The High path's hints for a voice's block: its note's period, its row's own effect, and whether a note began. Read only.
void SoundPlayer::hint(std::uint16_t voice, VoiceBlock& out) {
    const std::uint16_t place = word(w16(kNote + voice));
    out.period = place >= 1 && place <= kPeriodCount ? word(w16(kPeriods + (place - 1) * 2)) : 0;
    out.effect = row_effect_[voice / 2u];
    out.note_begins = row_note_[voice / 2u];
    row_note_[voice / 2u] = false;
}

}  // namespace systems
