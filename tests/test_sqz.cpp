// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
// Unpacker tests on synthetic data only: small encoders written here, round trips, and malformed input.
#include <functional>
#include <random>
#include <string>

#include "doctest.h"
#include "formats/sqz.hpp"

using formats::Bytes;

namespace {

void check(const char* name, bool ok) { CHECK_MESSAGE(ok, name); }

bool throws(const std::function<void()>& f) {
    try {
        f();
    } catch (const formats::BadFile&) {
        return true;
    }
    return false;
}

// LZ stream: the bits and the bytes interleave as the decoder reads them. A bit word is reserved
// in the output when its first bit is written, which is how the reader meets them.
class LzWriter {
public:
    explicit LzWriter(std::size_t size) {
        out_ = {0xb4, 0x4c, 0xcd, 0x21, 0x9d, 0x89, 0x64, 0x6c, 0x7a, 0, 0, 0, 0, 0,
                static_cast<std::uint8_t>((size >> 16) << 2), static_cast<std::uint8_t>(size),
                static_cast<std::uint8_t>(size >> 8)};
    }
    void bit(int b) {
        if (first_) {
            reserve();
            first_ = false;
        }
        if (b) out_[slot_ + count_ / 8] |= static_cast<std::uint8_t>(1u << (count_ % 8));
        if (++count_ == 16) {
            count_ = 0;
            reserve();  // the reader reloads straight after the 16th bit
        }
    }
    void byte(std::uint8_t v) { out_.push_back(v); }
    Bytes finish() { return out_; }

private:
    void reserve() {
        slot_ = out_.size();
        out_.push_back(0);
        out_.push_back(0);
    }
    Bytes out_;
    std::size_t slot_ = 0;
    int count_ = 0;
    bool first_ = true;
};

// Literals, then matches of every length form at near and far offsets.
Bytes make_lz(const Bytes& plain, const std::function<void(LzWriter&, Bytes&)>& body) {
    LzWriter w(plain.size());
    Bytes built;
    body(w, built);
    w.bit(0);  // the end marker: short form, low byte 0xff
    w.bit(0);
    w.byte(0xff);
    w.bit(0);
    return w.finish();
}

void lit(LzWriter& w, Bytes& b, std::uint8_t v) {
    w.bit(1);
    w.byte(v);
    b.push_back(v);
}

void copy(Bytes& b, std::size_t back, std::size_t n) {
    for (std::size_t i = 0; i < n; ++i) b.push_back(b[b.size() - back]);
}

// Length 2, offset 1..255: 0 0 <byte> 0.
void short_match(LzWriter& w, Bytes& b, int back) {
    w.bit(0);
    w.bit(0);
    w.byte(static_cast<std::uint8_t>(0x100 - back));
    w.bit(0);
    copy(b, static_cast<std::size_t>(back), 2);
}

// Length 3 to 6 with a one-bit high offset part: 0 1 <byte> h 1 then 0s and a 1.
void far_match(LzWriter& w, Bytes& b, int back, int length) {
    const int v = 0x10000 - back;
    w.bit(0);
    w.bit(1);
    w.byte(static_cast<std::uint8_t>(v));
    w.bit((v >> 8) & 1);  // back must fit: high byte 0xfe or 0xff
    w.bit(1);
    for (int n = 3; n < length; ++n) w.bit(0);
    w.bit(1);
    copy(b, static_cast<std::size_t>(back), static_cast<std::size_t>(length));
}

// Length 0x11 + n, from a whole byte.
void long_match(LzWriter& w, Bytes& b, int back, int n) {
    const int v = 0x10000 - back;
    w.bit(0);
    w.bit(1);
    w.byte(static_cast<std::uint8_t>(v));
    w.bit((v >> 8) & 1);
    w.bit(1);
    for (int i = 0; i < 4; ++i) w.bit(0);
    w.bit(0);
    w.bit(1);
    w.byte(static_cast<std::uint8_t>(n));
    copy(b, static_cast<std::size_t>(back), static_cast<std::size_t>(n) + 0x11);
}

void test_lz() {
    Bytes plain;
    {
        LzWriter dry(0);
        const auto script = [](LzWriter& w, Bytes& b) {
            for (int i = 0; i < 40; ++i) lit(w, b, static_cast<std::uint8_t>(i * 7 + 1));
            short_match(w, b, 3);
            far_match(w, b, 10, 3);
            far_match(w, b, 12, 6);
            long_match(w, b, 20, 5);
            for (int i = 0; i < 700; ++i) lit(w, b, static_cast<std::uint8_t>(i));
            far_match(w, b, 400, 4);
        };
        script(dry, plain);
        const Bytes packed = make_lz(plain, script);
        check("lz: round trip", formats::unpack(packed) == plain);
        check("lz: dispatch", formats::packing_of(packed) == formats::Packing::Lz);
        Bytes wrong = packed;
        wrong[5] ^= 1;
        check("lz: bad tag rejected", throws([&] { formats::unpack_lz(wrong); }));
        Bytes shorter(packed.begin(), packed.begin() + 40);
        check("lz: truncated rejected", throws([&] { formats::unpack_lz(shorter); }));
        Bytes badsize = packed;
        badsize[15] ^= 1;
        check("lz: wrong size rejected", throws([&] { formats::unpack_lz(badsize); }));
    }
    const auto before_start = [](LzWriter& w, Bytes& b) {
        lit(w, b, 1);
        w.bit(0);
        w.bit(0);
        w.byte(0x10);
        w.bit(0);
    };
    check("lz: offset before start rejected", throws([&] { formats::unpack_lz(make_lz(Bytes(3), before_start)); }));
}

void test_huffman() {
    // Tree: 0 -> literal 'a'; 10 -> literal 'b'; 110 -> run of 3 (leaf 0x103); 1110 -> run, count in next
    // symbol (0x100); 1111 -> literal 'c'. Node words: left, right. Leaf: top bit set.
    const auto leaf = [](int v) { return static_cast<std::uint16_t>(0x8000 | v); };
    const std::vector<std::uint16_t> nodes = {leaf('a'), 4, leaf('b'), 8, leaf(0x103), 12, leaf(0x100), leaf('c')};
    Bytes t;
    for (auto n : nodes) {
        t.push_back(static_cast<std::uint8_t>(n));
        t.push_back(static_cast<std::uint8_t>(n >> 8));
    }
    const std::string bits = "0" "10" "110" "1111" "1110" "10";  // a b (run 3) c (run, count 'b'=98)
    Bytes stream;
    for (std::size_t i = 0; i < bits.size(); i += 8) {
        int v = 0;
        for (std::size_t k = 0; k < 8; ++k) v = (v << 1) | (i + k < bits.size() && bits[i + k] == '1');
        stream.push_back(static_cast<std::uint8_t>(v));
    }
    if (stream.size() % 2) stream.push_back(0);
    Bytes plain = {'a', 'b', 'b', 'b', 'b', 'c'};
    plain.insert(plain.end(), 98, 'c');
    Bytes packed = {0, 0, static_cast<std::uint8_t>(plain.size()), 0, static_cast<std::uint8_t>(t.size()), 0};
    packed.insert(packed.end(), t.begin(), t.end());
    packed.insert(packed.end(), stream.begin(), stream.end());
    check("huffman: round trip", formats::unpack(packed) == plain);
    check("huffman: dispatch", formats::packing_of(packed) == formats::Packing::Huffman);
    Bytes big = packed;
    big[3] = 0x10;
    check("huffman: stream too short for size rejected", throws([&] { formats::unpack_huffman(big); }));
    // One more bit, so the stream has an odd byte count: 0 is 'a'.
    Bytes odd = packed;
    odd.push_back(0);
    odd[2] = static_cast<std::uint8_t>(plain.size() + 1);
    Bytes odd_plain = plain;
    odd_plain.push_back('a');
    check("huffman: odd last byte still reads", formats::unpack_huffman(odd) == odd_plain);
}

// Plain LZW encoder with this variant's width rule, resetting when the dictionary fills.
Bytes make_lzw(const Bytes& plain) {
    Bytes out = {static_cast<std::uint8_t>(plain.size() >> 16), 0x10, static_cast<std::uint8_t>(plain.size()),
                 static_cast<std::uint8_t>(plain.size() >> 8)};
    std::uint32_t acc = 0;
    int have = 0;
    const auto put = [&](int code, int width) {
        acc = (acc << width) | static_cast<std::uint32_t>(code);
        have += width;
        while (have >= 8) {
            out.push_back(static_cast<std::uint8_t>(acc >> (have - 8)));
            have -= 8;
            acc &= (1u << have) - 1u;
        }
    };
    std::vector<std::vector<std::uint8_t>> dict;
    const auto reset_dict = [&] {
        dict.assign(0x102, {});
        for (int i = 0; i < 0x100; ++i) dict[static_cast<std::size_t>(i)] = {static_cast<std::uint8_t>(i)};
    };
    reset_dict();
    int width = 9, top = 512;
    std::size_t i = 0;
    int pending = -1;
    while (i < plain.size()) {
        std::size_t best = plain[i], best_len = 1;
        if (pending >= 0) {
            for (std::size_t d = 0x102; d < dict.size(); ++d) {
                const auto& e = dict[d];
                if (e.size() > best_len && i + e.size() <= plain.size() &&
                    std::equal(e.begin(), e.end(), plain.begin() + static_cast<long>(i))) {
                    best = d;
                    best_len = e.size();
                }
            }
        }
        if (pending >= 0 && static_cast<int>(dict.size()) == top && width != 12) {
            ++width;
            top <<= 1;
        }
        put(static_cast<int>(best), width);
        if (pending >= 0) {
            auto e = dict[static_cast<std::size_t>(pending)];
            e.push_back(plain[i]);
            dict.push_back(e);
            if (dict.size() >= 3000) {
                if (static_cast<int>(dict.size()) == top && width != 12) {
                    ++width;
                    top <<= 1;
                }
                put(0x100, width);
                reset_dict();
                width = 9;
                top = 512;
                pending = -1;
                i += best_len;
                continue;
            }
        }
        pending = static_cast<int>(best);
        i += best_len;
    }
    if (have) put(0, 8 - have);
    out.insert(out.end(), 4, 0);
    return out;
}

void test_lzw() {
    std::mt19937 rng(1992);
    Bytes plain;
    for (int i = 0; i < 6000; ++i) plain.push_back(static_cast<std::uint8_t>(rng() % 5 == 0 ? rng() : 'x' + i % 3));
    const Bytes packed = make_lzw(plain);
    check("lzw: round trip through width growth and a clear", formats::unpack(packed) == plain);
    check("lzw: dispatch", formats::packing_of(packed) == formats::Packing::Lzw);
    Bytes bad = packed;
    bad[4] = 0xff;  // first code past the literals
    bad[5] = 0xff;
    check("lzw: non-literal after reset rejected", throws([&] { formats::unpack_lzw(bad); }));
    Bytes shorter(packed.begin(), packed.begin() + 50);
    check("lzw: truncated rejected", throws([&] { formats::unpack_lzw(shorter); }));
}

}  // namespace

TEST_CASE("the LZ packing") { test_lz(); }
TEST_CASE("the Huffman packing") { test_huffman(); }
TEST_CASE("the LZW packing") { test_lzw(); }

// The fuzzer's first find: this size went straight to a reserve, 4 GB of it from 4 bytes.
TEST_CASE("a huffman file claiming too much is refused before anything's allocated") {
    const formats::Bytes in{0xff, 0xff, 0xff, 0xff, 0, 0, 0, 0};
    CHECK_THROWS_AS(formats::unpack_huffman(in), formats::BadFile);
}
