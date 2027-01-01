// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "formats/sqz.hpp"

#include <array>

namespace formats {
namespace {

constexpr std::size_t kMaxOutput = 1u << 24;

std::uint8_t byte_at(const Bytes& in, std::size_t p) {
    if (p >= in.size()) throw BadFile("truncated");
    return in[p];
}

// LSB-first words. A word is reloaded right after its 16th bit, before the next use (cs:14ef).
class LzBits {
public:
    LzBits(const Bytes& data, std::size_t start) : in_(data), pos_(start) { load(); }

    int bit() {
        const int b = cur_ & 1;
        cur_ = static_cast<std::uint16_t>(cur_ >> 1);
        if (--left_ == 0) load();
        return b;
    }
    std::uint8_t byte() { return byte_at(in_, pos_++); }

private:
    void load() {
        cur_ = word_at(in_, pos_);
        pos_ += 2;
        left_ = 16;
    }

    const Bytes& in_;
    std::size_t pos_;
    std::uint16_t cur_ = 0;
    int left_ = 0;
};

int shift_in(int high, LzBits& s) { return ((high << 1) | s.bit()) & 0xff; }

// cs:1553 and cs:155d: the high byte of a far match's offset.
int far_offset_high(LzBits& s) {
    int high = shift_in(0xff, s);
    if (s.bit()) return high;
    int step = 2;
    for (int i = 0; i < 3; ++i) {
        if (s.bit()) break;
        high = shift_in(high, s);
        step *= 2;
    }
    return (high - step) & 0xff;
}

// cs:1577: a far match's length.
std::size_t far_length(LzBits& s) {
    int n = 2;
    for (int i = 0; i < 4; ++i) {
        ++n;
        if (s.bit()) return static_cast<std::size_t>(n);
    }
    if (s.bit()) return static_cast<std::size_t>(n) + 1 + static_cast<std::size_t>(s.bit());  // cs:158f
    if (s.bit()) return static_cast<std::size_t>(s.byte()) + 0x11;  // cs:15ba
    int v = 0;  // cs:15a7
    for (int i = 0; i < 3; ++i) v = (v << 1) | s.bit();
    return static_cast<std::size_t>(v) + 9;
}

void copy_match(Bytes& out, std::size_t back, std::size_t length) {
    if (back > out.size()) throw BadFile("an offset before the start");
    for (std::size_t i = 0; i < length; ++i) out.push_back(out[out.size() - back]);
    if (out.size() > kMaxOutput) throw BadFile("output too large");
}

// Walks the stored tree from its root, one bit at a time. A word with its top bit set is a leaf (cs:11d4).
class HuffmanSymbols {
public:
    explicit HuffmanSymbols(const Bytes& in) : in_(in), tree_size_(word_at(in, 4)), pos_(kTree + tree_size_) {
        if (pos_ > in.size()) throw BadFile("a tree past the end");
    }

    bool ended() const { return ended_; }

    std::uint16_t next() {
        std::size_t node = 0;
        for (int depth = 0; depth < 0x10000; ++depth) {
            if (left_ == 0 && !load()) return 0;
            const bool one = (cur_ & 0x8000) != 0;
            cur_ = static_cast<std::uint16_t>(cur_ << 1);
            --left_;
            const std::size_t at = node + (one ? 2 : 0);
            if (at + 1 >= tree_size_) throw BadFile("a node past the tree");
            const std::uint16_t word = word_at(in_, kTree + at);
            if (word & 0x8000) return word & 0x7fff;
            node = word;
        }
        throw BadFile("a looping tree");
    }

private:
    static constexpr std::size_t kTree = 6;

    // cs:11cc: big-endian. cs:11bf: the file running out ends the output. An odd last byte stands alone (cs:11c3 rounds its
    // count up); the other half is stale buffer in the original, and no file depends on it.
    bool load() {
        if (pos_ >= in_.size()) {
            ended_ = true;
            return false;
        }
        const int low = pos_ + 1 < in_.size() ? in_[pos_ + 1] : 0;
        cur_ = static_cast<std::uint16_t>((in_[pos_] << 8) | low);
        pos_ += 2;
        left_ = 16;
        return true;
    }

    const Bytes& in_;
    std::size_t tree_size_;
    std::size_t pos_;
    std::uint16_t cur_ = 0;
    int left_ = 0;
    bool ended_ = false;
};

// cs:114b and cs:115e: a run's count, in the symbol or in the next ones.
std::size_t run_count(std::uint16_t symbol, HuffmanSymbols& symbols) {
    const std::size_t count = symbol & 0xff;
    if (count == 0) return symbols.next();
    if (count != 1) return count;
    const std::size_t high = symbols.next() & 0xff;
    return (high << 8) | (symbols.next() & 0xff);
}

class LzwDecoder {
public:
    explicit LzwDecoder(const Bytes& in) : in_(in) {}

    void restart(Bytes& out) {
        width_ = 9;
        top_ = 512;
        next_ = kFirst;
        const int code = read_code();
        if (code > 0xff && code != kReset) throw BadFile("a non-literal after a reset");
        if (code != kReset) {
            prev_ = code;
            last_ = static_cast<std::uint8_t>(code);
            out.push_back(last_);
        }
    }

    void step(Bytes& out) {
        const int code = read_code();
        if (code == kClear || code == kReset) {
            restart(out);
            return;
        }
        expand(code, out);
        if (next_ < kDict) {
            suffix_[static_cast<std::size_t>(next_)] = last_;
            prefix_[static_cast<std::size_t>(next_)] = static_cast<std::uint16_t>(prev_);
            ++next_;
        }
        prev_ = code;
    }

private:
    static constexpr int kClear = 0x100, kReset = 0x101, kFirst = 0x102, kDict = 4096;

    int read_code() {
        if (next_ == top_ && width_ != 12) {
            ++width_;
            top_ <<= 1;
        }
        // At least one byte per code (cs:1208's reader), so a stream may end with spare bytes.
        acc_ = (acc_ << 8) | byte_at(in_, pos_++);
        have_ += 8;
        if (have_ < width_) {
            acc_ = (acc_ << 8) | byte_at(in_, pos_++);
            have_ += 8;
        }
        const int code = static_cast<int>(acc_ >> (have_ - width_));
        have_ -= width_;
        acc_ &= (1u << have_) - 1u;
        return code;
    }

    void expand(int code, Bytes& out) {
        std::size_t sp = 0;
        if (code >= next_) {
            if (code != next_) throw BadFile("a bad code");
            stack_[sp++] = last_;
            code = prev_;
        }
        while (code >= 0x100) {
            if (sp + 1 >= stack_.size()) throw BadFile("a looping dictionary");
            stack_[sp++] = suffix_[static_cast<std::size_t>(code)];
            code = prefix_[static_cast<std::size_t>(code)];
        }
        last_ = static_cast<std::uint8_t>(code);
        stack_[sp++] = last_;
        while (sp > 0) out.push_back(stack_[--sp]);
    }

    const Bytes& in_;
    std::array<std::uint16_t, kDict> prefix_{};
    std::array<std::uint8_t, kDict> suffix_{};
    std::array<std::uint8_t, kDict + 1> stack_{};
    std::size_t pos_ = 4;
    std::uint32_t acc_ = 0;
    int have_ = 0;
    int width_ = 9;
    int next_ = kFirst;
    int top_ = 512;
    int prev_ = 0;
    std::uint8_t last_ = 0;
};

}  // namespace

std::uint16_t word_at(const Bytes& in, std::size_t at) {
    return static_cast<std::uint16_t>(byte_at(in, at) | (byte_at(in, at + 1) << 8));
}

Packing packing_of(const Bytes& in) {
    if (in.size() < 6) throw BadFile("too short");
    if (in[0] == 0xb4 && in[1] == 0x4c) return Packing::Lz;
    if (in[1] == 0x10) return Packing::Lzw;
    return Packing::Huffman;
}

Bytes unpack_lz(const Bytes& in) {
    if (word_at(in, 4) != 0x899d || word_at(in, 6) != 0x6c64) throw BadFile("a bad tag");  // cs:1450
    const std::size_t size = (static_cast<std::size_t>(byte_at(in, 0xe) >> 2) << 16) | word_at(in, 0xf);
    Bytes out = unpack_lz_stream(in, 0x11);
    if (out.size() != size) throw BadFile("the wrong size");
    return out;
}

Bytes unpack_lz_stream(const Bytes& in, std::size_t start) {
    Bytes out;
    LzBits s(in, start);
    for (;;) {
        if (s.bit()) {  // cs:14f7
            out.push_back(s.byte());
            continue;
        }
        const bool far = s.bit() != 0;
        const std::uint8_t low = s.byte();
        int high = 0xff;
        std::size_t length = 2;
        if (far) {
            high = far_offset_high(s);
            length = far_length(s);
        } else if (s.bit()) {  // cs:151c: 3 more offset bits
            for (int i = 0; i < 3; ++i) high = shift_in(high, s);
            high = (high - 1) & 0xff;
        } else if (low == 0xff) {  // cs:150e: the end marker
            return out;
        }
        copy_match(out, 0x10000u - ((static_cast<std::size_t>(high) << 8) | low), length);
    }
}

Bytes unpack_huffman(const Bytes& in) {
    const std::size_t size = (static_cast<std::size_t>(word_at(in, 0)) << 16) | word_at(in, 2);
    if (size > kMaxOutput) throw BadFile("output too large");
    HuffmanSymbols symbols(in);
    Bytes out;
    out.reserve(size);
    while (out.size() < size) {
        const std::uint16_t symbol = symbols.next();
        if (symbols.ended()) break;
        if (symbol < 0x100) {  // cs:1178: a literal
            out.push_back(static_cast<std::uint8_t>(symbol));
            continue;
        }
        const std::size_t count = run_count(symbol, symbols);
        if (symbols.ended()) break;
        if (out.empty()) throw BadFile("a run with nothing to repeat");
        if (out.size() + count > kMaxOutput) throw BadFile("output too large");
        out.insert(out.end(), count, out.back());
    }
    if (out.size() < size) throw BadFile("the wrong size");
    out.resize(size);
    return out;
}

Bytes unpack_lzw(const Bytes& in) {
    const std::size_t size = (static_cast<std::size_t>(byte_at(in, 0) & 0x0f) << 16) | word_at(in, 2);
    LzwDecoder decoder(in);
    Bytes out;
    out.reserve(size);
    decoder.restart(out);
    while (out.size() < size) decoder.step(out);
    if (out.size() != size) throw BadFile("the wrong size");
    return out;
}

Bytes unpack(const Bytes& in) {
    switch (packing_of(in)) {
        case Packing::Lz: return unpack_lz(in);
        case Packing::Lzw: return unpack_lzw(in);
        case Packing::Huffman: return unpack_huffman(in);
    }
    throw BadFile("an unknown packing");
}

}  // namespace formats
