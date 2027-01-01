// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
// LZR, the save's packing: whatever goes in comes out, a damaged stream never reads or writes past its bounds, and the stream
// for a given input is pinned, so a change to the format or the encoder's choices shows, and every machine packs alike.
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

#include "doctest.h"
#include "formats/lzr.hpp"

namespace {

using formats::Bytes;

struct Noise {
    std::uint32_t seed;
    std::uint8_t next() {
        seed = seed * 1664525u + 1013904223u;
        return static_cast<std::uint8_t>(seed >> 24);
    }
};

Bytes random_bytes(std::size_t size, std::uint32_t seed) {
    Noise noise{seed};
    Bytes out(size);
    for (std::uint8_t& b : out) b = noise.next();
    return out;
}

// Random bytes, then copies from every distance slot's range back, of lengths from 2 to past the longest match.
Bytes distances_of_every_slot() {
    Bytes out = random_bytes(4096, 7);
    Noise noise{11};
    for (std::size_t distance = 1; distance < (std::size_t{1} << 20); distance = distance * 3 / 2 + 1) {
        while (out.size() < distance + 64) out.push_back(noise.next());
        const std::size_t length = 2 + distance % 300;
        for (std::size_t i = 0; i < length; ++i) out.push_back(out[out.size() - distance]);
        for (int i = 0; i < 5; ++i) out.push_back(noise.next());
    }
    return out;
}

// Like a save: long nothings, rows that repeat with a byte changed here and there, and stretches of noise.
Bytes save_like() {
    Bytes out(150000, 0);
    Noise noise{3};
    for (std::size_t row = 0; row < 400; ++row) {
        for (std::size_t x = 0; x < 160; ++x) out[20000 + row * 160 + x] = static_cast<std::uint8_t>((x * 7 + row / 16) % 23);
        out[20000 + row * 160 + noise.next() % 160] = noise.next();
    }
    for (std::size_t i = 100000; i < 104000; ++i) out[i] = noise.next();
    return out;
}

Bytes text_like() {
    const std::string words[] = {"the ", "caveman ", "runs ", "over ", "a ", "hill ", "and ", "jumps. ", "Then ", "food "};
    Noise noise{5};
    std::string text;
    while (text.size() < 60000) text += words[noise.next() % 10];
    return {text.begin(), text.end()};
}

std::vector<Bytes> shapes() {
    return {{}, {42}, {1, 2, 3}, Bytes(300000, 0), Bytes(1000, 0xff), random_bytes(70000, 1), text_like(), save_like(), distances_of_every_slot()};
}

std::uint64_t fnv(const Bytes& bytes) {
    std::uint64_t hash = 0xcbf29ce484222325ULL;
    for (const std::uint8_t byte : bytes) hash = (hash ^ byte) * 0x100000001b3ULL;
    return hash;
}

}  // namespace

TEST_CASE("lzr: whatever goes in comes out, of every shape") {
    for (const Bytes& raw : shapes()) {
        CAPTURE(raw.size());
        const Bytes packed = formats::lzr_pack(raw);
        CHECK(formats::lzr_unpack(packed.data(), packed.size(), raw.size()) == raw);
    }
}

TEST_CASE("lzr: nothing packs to almost nothing, and noise to about itself") {
    CHECK(formats::lzr_pack(Bytes(300000, 0)).size() < 200);
    const Bytes noise = random_bytes(70000, 1);
    CHECK(formats::lzr_pack(noise).size() < noise.size() + noise.size() / 50);
    CHECK(formats::lzr_pack(save_like()).size() < 8000);
}

TEST_CASE("lzr: a stream cut short or with a byte changed gives the size asked for, or BadFile, and nothing past either") {
    const Bytes raw = save_like();
    const Bytes packed = formats::lzr_pack(raw);
    int refused = 0, wrong = 0;
    const auto attempt = [&](const Bytes& stream) {
        try {
            const Bytes back = formats::lzr_unpack(stream.data(), stream.size(), raw.size());
            REQUIRE(back.size() == raw.size());
            wrong += back != raw ? 1 : 0;
        } catch (const formats::BadFile&) {
            ++refused;
        }
    };
    for (std::size_t cut = 0; cut < packed.size(); cut += 97) attempt(Bytes(packed.begin(), packed.begin() + static_cast<std::ptrdiff_t>(cut)));
    for (std::size_t at = 0; at < packed.size(); at += 13) {
        Bytes damaged = packed;
        damaged[at] = static_cast<std::uint8_t>(damaged[at] ^ (1u << (at % 8)));
        attempt(damaged);
    }
    CHECK(refused + wrong > 0);  // damage shows, one way or the other: the save's sum tells a wrong one
    for (std::uint32_t seed = 0; seed < 200; ++seed) attempt(random_bytes(64 + seed * 7, seed));
}

TEST_CASE("lzr: the same bytes in, the same stream out, pinned") {
    // A change to the format or to the encoder's choices moves these: check the round trips and the sizes, then pin them again.
    const Bytes save = formats::lzr_pack(save_like());
    const Bytes slots = formats::lzr_pack(distances_of_every_slot());
    CHECK(save.size() == 5754);
    CHECK(fnv(save) == 0x942b6a8baffab28fULL);
    CHECK(slots.size() == 705714);
    CHECK(fnv(slots) == 0xbe8d3b32246a423fULL);
}
