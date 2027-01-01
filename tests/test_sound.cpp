// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

#include "doctest.h"
#include "systems/sound_effects.hpp"
#include "systems/sound_player.hpp"
#include "systems/sound_render.hpp"

namespace {

// A program with a step table that plays each note at one source byte per output byte, a module of one looping sine, and no other data.
struct Setup {
    std::vector<std::uint8_t> program = std::vector<std::uint8_t>(0x10000);
    std::vector<std::uint8_t> module;

    Setup(int period_samples, int volume, int effect_id = -1, int effect_len = 0) {
        program[0xe75] = 0x58;
        program[0xe76] = 0x03;  // the first period is 856
        if (effect_id >= 0) {
            program[static_cast<std::size_t>(0x100b + effect_id * 4)] = static_cast<std::uint8_t>(effect_len);
            program[static_cast<std::size_t>(0x100c + effect_id * 4)] = static_cast<std::uint8_t>(effect_len >> 8);
        }
        module.assign(1084 + 1024, 0);
        const int words = period_samples / 2;
        module[20 + 22] = static_cast<std::uint8_t>(words >> 8);
        module[20 + 23] = static_cast<std::uint8_t>(words);
        module[20 + 25] = static_cast<std::uint8_t>(volume);
        module[20 + 28] = static_cast<std::uint8_t>(words >> 8);
        module[20 + 29] = static_cast<std::uint8_t>(words);
        module[950] = 1;  // one order, of pattern 0
        module[1080] = 'M';
        module[1081] = '.';
        module[1082] = 'K';
        module[1083] = '.';
        module[1084 + 0] = 0x03;  // period 856 in the note's two bytes
        module[1084 + 1] = 0x58;
        module[1084 + 2] = 0x10;  // instrument 1
        for (int i = 0; i < period_samples; ++i) {
            module.push_back(static_cast<std::uint8_t>(static_cast<std::int8_t>(100.0 * std::sin(2.0 * 3.14159265358979 * i / period_samples))));
        }
    }
    core::ProgramData data() const { return core::ProgramData(program.data()); }
};

double peak_of(const std::vector<float>& v, std::size_t from = 0) {
    double peak = 0.0;
    for (std::size_t i = from; i < v.size(); ++i) peak = std::max(peak, std::fabs(static_cast<double>(v[i])));
    return peak;
}

}  // namespace

TEST_CASE("sound: nothing's mixed until music starts, and F3 stops the blocks and holds the music") {
    Setup setup(32, 64);
    systems::SoundPlayer player(setup.data(), std::vector<std::uint8_t>(16), {});
    CHECK_FALSE(player.mix_block());
    player.start_music(9, setup.module, false);
    CHECK(player.mix_block());
    player.toggle();
    CHECK_FALSE(player.mix_block());
    player.toggle();
    CHECK(player.mix_block());
}

TEST_CASE("sound: the attract demo starts no music, and a place already playing doesn't restart") {
    Setup setup(32, 64);
    systems::SoundPlayer player(setup.data(), std::vector<std::uint8_t>(16), {});
    player.start_music(9, setup.module, true);
    CHECK_FALSE(player.mix_block());
    player.start_music(9, setup.module, false);
    CHECK(player.mix_block());
    CHECK(player.voice(0).count > 0);
    const std::uint8_t ticks_left = player.variables()[1];
    player.start_music(9, setup.module, false);
    REQUIRE(player.mix_block());
    CHECK(player.variables()[1] == ticks_left - 1);
}

TEST_CASE("sound: an effect takes the fourth voice, then gives it back") {
    Setup setup(32, 64, 2, 168 * 2);
    systems::SoundPlayer player(setup.data(), std::vector<std::uint8_t>(168 * 2, 0x80), {});
    player.start_music(9, setup.module, false);
    player.start_effect(2);
    REQUIRE(player.mix_block());
    CHECK(player.effect_count() == 168);
    REQUIRE(player.mix_block());
    CHECK(player.effect_count() == 168);
    REQUIRE(player.mix_block());
    CHECK(player.effect_count() == 0);
}

TEST_CASE("sound: the rendered voice stays a clean sine, with nothing near Nyquist") {
    Setup setup(32, 64);
    systems::SoundPlayer player(setup.data(), std::vector<std::uint8_t>(16), {});
    systems::SoundRenderer renderer(48000, systems::SoundRenderer::Quality::Hq, 0.0f);
    player.start_music(9, setup.module, false);
    std::vector<float> out;
    for (int block = 0; block < 60; ++block) {
        REQUIRE(player.mix_block());
        renderer.render(player, out);
    }
    const std::size_t settled = out.size() / 2;
    CHECK(peak_of(out, settled) > 0.1);
    CHECK(peak_of(out, settled) < 0.8);
    double largest_step = 0.0;
    for (std::size_t i = settled + 2; i < out.size(); i += 2) largest_step = std::max(largest_step, std::fabs(static_cast<double>(out[i] - out[i - 2])));
    // The sine moves at most 2 pi f / rate times its height per frame; f is at most 8403 / 32 here, times the step of 1.
    CHECK(largest_step < peak_of(out, settled) * 2.0 * 3.15 * (8404.0 / 32.0) / 48000.0 * 1.2);
}

TEST_CASE("sound: faithful holds each of the card's bytes") {
    Setup setup(32, 64);
    systems::SoundPlayer player(setup.data(), std::vector<std::uint8_t>(16), {});
    systems::SoundRenderer renderer(48000, systems::SoundRenderer::Quality::Faithful, 0.0f);
    player.start_music(9, setup.module, false);
    std::vector<float> out;
    REQUIRE(player.mix_block());
    renderer.render(player, out);
    CHECK(out.size() % 2 == 0);
    CHECK(out.size() / 2 >= 959);
    CHECK(out.size() / 2 <= 960);
    for (std::size_t i = 0; i + 1 < out.size(); i += 2) CHECK(out[i] == out[i + 1]);
}

namespace {

// How loud a run of rendered blocks is, past its first, while the DC filter settles.
float loudness(systems::SoundRenderer& renderer, systems::SoundPlayer& player) {
    std::vector<float> out;
    for (int block = 0; block < 40; ++block) {
        player.mix_block();
        out.clear();
        renderer.render(player, out);
    }
    float sum = 0.0f;
    for (const float sample : out) sum += sample * sample;
    return std::sqrt(sum / static_cast<float>(out.size()));
}

}  // namespace

TEST_CASE("sound: the music's level moves the voices, and the effects' doesn't") {
    const auto quiet_or_not = [](float music, float effects, systems::SoundRenderer::Quality quality) {
        Setup setup(64, 0x40);
        systems::SoundPlayer player(setup.data(), std::vector<std::uint8_t>(16), {});
        player.start_music(9, setup.module, false);
        systems::SoundRenderer renderer(48000, quality, 0.0f);
        renderer.set_levels(music, effects, 0.0f);
        return loudness(renderer, player);
    };
    using Quality = systems::SoundRenderer::Quality;
    const float full = quiet_or_not(1.0f, 1.0f, Quality::Hq);
    CHECK(full > 0.01f);
    CHECK(quiet_or_not(0.5f, 1.0f, Quality::Hq) == doctest::Approx(full / 2.0f).epsilon(0.05));
    CHECK(quiet_or_not(0.0f, 1.0f, Quality::Hq) < full / 100.0f);
    CHECK(quiet_or_not(1.0f, 0.0f, Quality::Hq) == doctest::Approx(full).epsilon(0.01));
    const float card = quiet_or_not(1.0f, 1.0f, Quality::Faithful);
    CHECK(card > 0.01f);
    CHECK(quiet_or_not(0.0f, 1.0f, Quality::Faithful) < card / 100.0f);
}

TEST_CASE("sound: a row's own effect rides on the voice, and lasts only its row") {
    Setup setup(32, 64);
    setup.module[1086] = 0x14;  // instrument 1, vibrato
    setup.module[1087] = 0x47;
    systems::SoundPlayer player(setup.data(), std::vector<std::uint8_t>(16), {});
    player.start_music(9, setup.module, false);
    REQUIRE(player.mix_block());
    CHECK(player.voice(0).period == 856);
    CHECK(player.voice(0).effect == 0x447);
    CHECK(player.voice(0).note_begins);
    CHECK(player.row_tick() == 0);
    REQUIRE(player.mix_block());
    CHECK(player.voice(0).effect == 0x447);  // the row's second tick
    CHECK_FALSE(player.voice(0).note_begins);
    for (int tick = 2; tick < 6; ++tick) REQUIRE(player.mix_block());
    REQUIRE(player.mix_block());
    CHECK(player.row_tick() == 0);
    CHECK(player.voice(0).effect == 0);  // the next row's empty: its effect's over, though the original keeps the word
    CHECK(player.voice(0).period == 856);
}

TEST_CASE("sound: an effect takes the block's fourth voice, and the fourth voice still carries") {
    Setup setup(32, 64, 2, 168 * 2);
    setup.module[1096] = 0x03;  // voice 3, its first row: a note
    setup.module[1097] = 0x58;
    setup.module[1098] = 0x10;  // instrument 1
    systems::SoundPlayer player(setup.data(), std::vector<std::uint8_t>(168 * 2, 0x80), {});
    player.start_music(9, setup.module, false);
    player.start_effect(2);
    REQUIRE(player.mix_block());
    CHECK(player.effect_count() > 0);  // the effect is in the block
    CHECK(player.voice(3).count > 0);  // yet the fourth voice still carries for the renderer
    CHECK(player.voice(3).period == 856);
    CHECK(player.voice(3).volume == 64);
}

TEST_CASE("sound: tremolo, 7, breathes the High path; 8, which ProTracker leaves unused, doesn't") {
    auto loudnesses = [](int command, int param) {
        Setup setup(64, 0x40);
        for (int row = 0; row < 64; ++row) {
            const auto at = static_cast<std::size_t>(1084 + row * 16);
            setup.module[at + 2] = static_cast<std::uint8_t>((row == 0 ? 0x10 : 0) | command);  // instrument 1 on the first row
            setup.module[at + 3] = static_cast<std::uint8_t>(param);
        }
        systems::SoundPlayer player(setup.data(), std::vector<std::uint8_t>(16), {});
        systems::SoundRenderer renderer(48000, systems::SoundRenderer::Quality::Hq, 0.0f);
        player.start_music(9, setup.module, false);
        std::vector<float> out;
        std::vector<double> rms;
        for (int block = 0; block < 40; ++block) {
            REQUIRE(player.mix_block());
            out.clear();
            renderer.render(player, out);
            double sum = 0.0;
            for (const float s : out) sum += static_cast<double>(s) * s;
            rms.push_back(std::sqrt(sum / static_cast<double>(out.size())));
        }
        return rms;
    };
    const auto spread = [](const std::vector<double>& rms) {
        double lo = 1e18, hi = 0.0;
        for (std::size_t i = 6; i < rms.size(); ++i) {
            lo = std::min(lo, rms[i]);
            hi = std::max(hi, rms[i]);
        }
        return lo > 1e-9 ? hi / lo : 1.0;
    };
    CHECK(spread(loudnesses(0x0, 0x00)) < 1.2);  // no effect: steady
    CHECK(spread(loudnesses(0x7, 0x4f)) > 2.5);  // tremolo at full depth: breathing
    CHECK(spread(loudnesses(0x8, 0xc2)) < 1.2);  // MYSTERY's 8c2: nothing
}

// ProTracker's effects, a tick at a time, on a note of period 428 at full volume.
systems::ToneTick tick_of(systems::Tone& tone, int effect, int tick, bool new_note = false) { return systems::tone_tick(tone, effect, tick, 428, 64, new_note); }

TEST_CASE("sound effects: an arpeggio steps the row's ticks through the note and its two intervals") {
    systems::Tone tone;
    const int chord = 0x037;  // FINAL's 0xy: 0, 3 and 7 semitones
    CHECK(tick_of(tone, chord, 0, true).rate == doctest::Approx(1.0));
    CHECK(tick_of(tone, chord, 1).rate == doctest::Approx(std::pow(2.0, 3.0 / 12.0)));
    CHECK(tick_of(tone, chord, 2).rate == doctest::Approx(std::pow(2.0, 7.0 / 12.0)));
    CHECK(tick_of(tone, chord, 3).rate == doctest::Approx(1.0));
}

TEST_CASE("sound effects: a slide moves the period after each row's first tick, and stays till the next note") {
    systems::Tone tone;
    CHECK(tick_of(tone, 0x201, 0, true).rate == doctest::Approx(1.0));  // PRES's 201
    CHECK(tick_of(tone, 0x201, 1).rate == doctest::Approx(428.0 / 429.0));
    CHECK(tick_of(tone, 0x201, 5).rate == doctest::Approx(428.0 / 430.0));
    CHECK(tick_of(tone, 0x000, 0).rate == doctest::Approx(428.0 / 430.0));  // a row without an effect keeps it
    CHECK(tick_of(tone, 0x108, 1).rate == doctest::Approx(428.0 / 422.0));  // and 1xx slides up
    CHECK(tick_of(tone, 0x000, 0, true).rate == doctest::Approx(1.0));  // a note starts it over
    systems::Tone low;
    for (int tick = 1; tick < 200; ++tick) tick_of(low, 0x2ff, tick);
    CHECK(tick_of(low, 0x2ff, 1).rate == doctest::Approx(428.0 / 856.0));  // no lower than ProTracker's lowest note
}

TEST_CASE("sound effects: vibrato swings the period by speed and depth, and keeps them when the row gives none") {
    systems::Tone tone;
    CHECK(tick_of(tone, 0x477, 0, true).rate == doctest::Approx(1.0));  // FINAL's 477: nothing on the row's first tick
    CHECK(tick_of(tone, 0x477, 1).rate == doctest::Approx(1.0));  // the sine starts at 0
    const double up = tick_of(tone, 0x400, 2).rate;  // 7 on: 255 sin(7 pi / 32) is 161, times 7 over 128 is 8 periods
    CHECK(up == doctest::Approx(428.0 / 436.0));
    CHECK(std::fabs(std::log2(up)) * 12.0 < 0.5);  // well under half a semitone
}

TEST_CASE("sound effects: e9x restarts the note every x ticks; e01 and 8xx do nothing") {
    systems::Tone tone;
    CHECK_FALSE(tick_of(tone, 0xe93, 0, true).restart);
    CHECK_FALSE(tick_of(tone, 0xe93, 1).restart);
    CHECK(tick_of(tone, 0xe93, 3).restart);
    CHECK_FALSE(tick_of(tone, 0xe93, 4).restart);
    const systems::ToneTick filter = tick_of(tone, 0xe01, 2);
    const systems::ToneTick eight = tick_of(tone, 0x8c2, 2);
    CHECK_FALSE(filter.restart);
    CHECK(filter.rate == doctest::Approx(1.0));
    CHECK(eight.rate == doctest::Approx(1.0));
    CHECK(eight.volume == 64);
}

TEST_CASE("sound effects: tremolo stays within silence and full volume") {
    systems::Tone tone;
    tick_of(tone, 0x7ff, 0, true);
    for (int tick = 1; tick < 64; ++tick) {
        const int volume = tick_of(tone, 0x7ff, tick).volume;
        CHECK(volume >= 0);
        CHECK(volume <= 64);
    }
}
