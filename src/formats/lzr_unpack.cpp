// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include <algorithm>
#include <array>

#include "formats/lzr.hpp"
#include "formats/lzr_coder.hpp"

namespace formats {
namespace {

using namespace lzr;

class Unpacker {
public:
    Unpacker(const std::uint8_t* in, std::size_t in_size, std::size_t size) : in_(in, in_size), in_size_(in_size), size_(size) { out_.reserve(size); }

    Bytes run() {
        while (out_.size() < size_) {
            const auto position = static_cast<int>(out_.size() & (kPositions - 1));
            if (in_.bit(models_.is_match[static_cast<std::size_t>(state_)][static_cast<std::size_t>(position)]) == 0) {
                literal();
            } else if (in_.bit(models_.is_repeat[static_cast<std::size_t>(state_)]) == 0) {
                match(position);
            } else {
                repeat(position);
            }
        }
        if (in_.read() != in_size_) throw BadFile("lzr: the stream doesn't end where its bytes do");
        return std::move(out_);
    }

private:
    void literal() {
        const unsigned before = out_.empty() ? 0 : out_.back();
        Model* models = models_.literal.data() + static_cast<std::size_t>(0x300) * (before >> (8 - kLiteralContext));
        unsigned symbol = 1;
        if (state_ >= 7) {  // after a match: the byte it points at foretells this one, until they part
            unsigned match_byte = at_distance(reps_[0]);
            while (symbol < 0x100) {
                const unsigned match_bit = (match_byte >> 7) & 1;
                match_byte <<= 1;
                const unsigned b = in_.bit(models[((1 + match_bit) << 8) + symbol]);
                symbol = (symbol << 1) | b;
                if (b != match_bit) break;
            }
        }
        while (symbol < 0x100) symbol = (symbol << 1) | in_.bit(models[symbol]);
        out_.push_back(static_cast<std::uint8_t>(symbol));
        state_ = after_literal(state_);
    }

    void match(int position) {
        const int length = length_of(models_.match_length, position);
        state_ = after_match(state_);
        const std::uint32_t distance = distance_of(length);
        reps_ = {distance, reps_[0], reps_[1], reps_[2]};
        copy(length);
    }

    void repeat(int position) {
        const auto s = static_cast<std::size_t>(state_);
        if (in_.bit(models_.is_repeat0[s]) == 0) {
            if (in_.bit(models_.is_repeat0_long[s][static_cast<std::size_t>(position)]) == 0) {
                state_ = after_short_repeat(state_);
                copy(1);
                return;
            }
        } else {
            std::uint32_t distance = 0;
            if (in_.bit(models_.is_repeat1[s]) == 0) {
                distance = reps_[1];
            } else if (in_.bit(models_.is_repeat2[s]) == 0) {
                distance = reps_[2];
                reps_[2] = reps_[1];
            } else {
                distance = reps_[3];
                reps_[3] = reps_[2];
                reps_[2] = reps_[1];
            }
            reps_[1] = reps_[0];
            reps_[0] = distance;
        }
        const int length = length_of(models_.repeat_length, position);
        state_ = after_repeat(state_);
        copy(length);
    }

    int length_of(LengthModels& m, int position) {
        const auto p = static_cast<std::size_t>(position);
        if (in_.bit(m.choice) == 0) return kMinMatch + static_cast<int>(in_.tree(m.low[p].data(), kLengthLowBits));
        if (in_.bit(m.choice2) == 0) return kMinMatch + kLengthLow + static_cast<int>(in_.tree(m.mid[p].data(), kLengthMidBits));
        return kMinMatch + kLengthLow + kLengthMid + static_cast<int>(in_.tree(m.high.data(), kLengthHighBits));
    }

    // A distance, less one, as LZMA codes it: a slot of its top two bits, then the rest.
    std::uint32_t distance_of(int length) {
        const auto lengths = static_cast<std::size_t>(std::min(length - kMinMatch, kLengthStates - 1));
        const auto slot = static_cast<int>(in_.tree(models_.slot[lengths].data(), kSlotBits));
        if (slot < 4) return static_cast<std::uint32_t>(slot);
        const int footer = (slot >> 1) - 1;
        const std::uint32_t base = (2u | (static_cast<std::uint32_t>(slot) & 1)) << footer;
        if (slot < kEndSlot) return base + in_.reverse_tree(models_.special.data() + base - static_cast<std::uint32_t>(slot), footer);
        // Read in the order they were written, a statement each: an expression's operands may run in any order (MSVC's differs).
        const std::uint32_t middle = in_.direct(footer - kAlignBits);
        const std::uint32_t low = in_.reverse_tree(models_.align.data(), kAlignBits);
        return base + (middle << kAlignBits) + low;
    }

    unsigned at_distance(std::uint32_t distance) const {
        if (distance >= out_.size()) throw BadFile("lzr: a distance before the start");
        return out_[out_.size() - distance - 1];
    }

    // `length` bytes from `reps_[0] + 1` back, cut at the size asked for.
    void copy(int length) {
        const std::uint32_t distance = reps_[0];
        at_distance(distance);
        const std::size_t count = std::min(static_cast<std::size_t>(length), size_ - out_.size());
        for (std::size_t i = 0; i < count; ++i) out_.push_back(out_[out_.size() - distance - 1]);
    }

    Decoder in_;
    std::size_t in_size_;
    std::size_t size_;
    Bytes out_;
    Models models_;
    std::array<std::uint32_t, 4> reps_{};
    int state_ = 0;
};

}  // namespace

Bytes lzr_unpack(const std::uint8_t* in, std::size_t in_size, std::size_t size) { return Unpacker(in, in_size, size).run(); }

}  // namespace formats
