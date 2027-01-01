// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
// LZR's shared parts (lzr.hpp): the range coder, its adaptive bit models, and what a stream's coded in. The scheme is LZMA's, as
// its public specification describes it: literals in the context of the byte before, or of the byte the last match points at;
// matches by length and distance, with the four last distances kept to repeat; every choice an adaptive binary probability.
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <vector>

#include "formats/sqz.hpp"

namespace formats::lzr {

inline constexpr int kModelBits = 11;              // a probability of a 0, of 2048
inline constexpr std::uint16_t kHalf = 1u << (kModelBits - 1);
inline constexpr int kMoveBits = 5;                // how fast a model follows what it sees
inline constexpr std::uint32_t kTop = 1u << 24;    // the range is kept above this, a byte at a time
inline constexpr int kLiteralContext = 3;          // the byte before's top bits a literal is coded in
inline constexpr int kPositionBits = 2;            // a match or a literal's place, mod 4
inline constexpr int kPositions = 1 << kPositionBits;
inline constexpr int kStates = 12;
inline constexpr int kMinMatch = 2;
inline constexpr int kMaxMatch = 273;
inline constexpr int kLengthLowBits = 3, kLengthMidBits = 3, kLengthHighBits = 8;
inline constexpr int kLengthLow = 1 << kLengthLowBits, kLengthMid = 1 << kLengthMidBits;
inline constexpr int kSlotBits = 6;
inline constexpr int kLengthStates = 4;            // a distance's slot is coded in its match's length, up to 5
inline constexpr int kEndSlot = 14;                // from this slot on, the middle bits go direct
inline constexpr int kAlignBits = 4;
inline constexpr int kSpecials = 115;  // the reverse trees of slots 4 to 13, end to end, from 1: slot s's at base - s

// What came last, as LZMA counts it: after a literal or a match, a repeat or a short repeat.
inline int after_literal(int state) { return state < 4 ? 0 : state < 10 ? state - 3 : state - 6; }
inline int after_match(int state) { return state < 7 ? 7 : 10; }
inline int after_repeat(int state) { return state < 7 ? 8 : 11; }
inline int after_short_repeat(int state) { return state < 7 ? 9 : 11; }

// A distance's slot: its top two bits and where they are.
inline int slot_of(std::uint32_t distance) {
    if (distance < 4) return static_cast<int>(distance);
    int top = 31;
    while ((distance >> top) == 0) --top;
    return top * 2 + static_cast<int>((distance >> (top - 1)) & 1);
}

using Model = std::uint16_t;

// What coding a bit with a model costs, in sixteenths of a bit: for the encoder's choices only, so a stream doesn't depend on it.
// From integers alone, so every machine chooses alike.
int price(Model model, unsigned value);
int tree_price(const Model* models, std::uint32_t value, int count);
int reverse_tree_price(const Model* models, std::uint32_t value, int count);
inline constexpr int kPriceOfDirectBit = 16;

struct LengthModels {
    Model choice = kHalf;
    Model choice2 = kHalf;
    std::array<std::array<Model, kLengthLow>, kPositions> low{};
    std::array<std::array<Model, kLengthMid>, kPositions> mid{};
    std::array<Model, 1 << kLengthHighBits> high{};
    LengthModels();
};

// Every probability a stream's coded with, each starting at a half.
struct Models {
    std::array<std::array<Model, kPositions>, kStates> is_match{};
    std::array<Model, kStates> is_repeat{};
    std::array<Model, kStates> is_repeat0{};
    std::array<std::array<Model, kPositions>, kStates> is_repeat0_long{};
    std::array<Model, kStates> is_repeat1{};
    std::array<Model, kStates> is_repeat2{};
    std::vector<Model> literal;  // 0x300 a context
    LengthModels match_length;
    LengthModels repeat_length;
    std::array<std::array<Model, 1 << kSlotBits>, kLengthStates> slot{};
    std::array<Model, kSpecials> special{};
    std::array<Model, 1 << kAlignBits> align{};
    Models();
};

class Encoder {
public:
    void bit(Model& model, unsigned value);
    void direct(std::uint32_t value, int count);  // `count` bits, top first, at a half each
    void tree(Model* models, std::uint32_t value, int count);  // top first
    void reverse_tree(Model* models, std::uint32_t value, int count);  // bottom first
    std::vector<std::uint8_t> finish();

private:
    void shift_low();
    std::vector<std::uint8_t> out_;
    std::uint64_t low_ = 0;
    std::uint32_t range_ = 0xffffffffu;
    std::uint8_t cache_ = 0;
    std::uint64_t cache_size_ = 1;
};

// Reads a stream. Past its end it reads zeros, so a damaged one ends in nonsense, never past what it was given; the caller says how
// much output it wants, so every loop ends.
class Decoder {
public:
    Decoder(const std::uint8_t* in, std::size_t size);
    unsigned bit(Model& model);
    std::uint32_t direct(int count);
    std::uint32_t tree(Model* models, int count);
    std::uint32_t reverse_tree(Model* models, int count);
    // How many bytes it has read, those past the end too: a whole stream's own length.
    std::size_t read() const { return read_; }

private:
    std::uint8_t next() {
        ++read_;
        return at_ < size_ ? in_[at_++] : 0;
    }
    void normalise();
    const std::uint8_t* in_;
    std::size_t size_;
    std::size_t at_ = 0;
    std::size_t read_ = 0;
    std::uint32_t range_ = 0xffffffffu;
    std::uint32_t code_ = 0;
};

}  // namespace formats::lzr
