// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include <algorithm>
#include <array>
#include <limits>

#include "formats/lzr.hpp"
#include "formats/lzr_coder.hpp"

namespace formats {
namespace {

using namespace lzr;

constexpr int kHashBits = 16;
constexpr int kChainDepth = 128;  // matches looked at a place, the longest kept
constexpr int kPricedLength = 8;  // a match this short is taken only where it costs less than its bytes as literals
constexpr std::uint32_t kNone = std::numeric_limits<std::uint32_t>::max();

class Packer {
public:
    explicit Packer(const Bytes& raw) : raw_(raw), head_(std::size_t{1} << kHashBits, kNone), chain_(raw.size(), kNone) {}

    Bytes run() {
        std::size_t at = 0;
        while (at < raw_.size()) at += step(at);
        return out_.finish();
    }

private:
    struct Found {
        int length = 0;
        std::uint32_t distance = 0;  // less one
    };

    // One literal, match or repeat at `at`, and how many bytes it took.
    std::size_t step(std::size_t at) {
        const Found repeat_found = best_repeat(at);
        const Found match_found = longest(at);
        insert(at);
        if (repeat_found.length >= kMinMatch && repeat_found.length + 1 >= match_found.length) {
            repeat(at, static_cast<int>(repeat_found.distance), repeat_found.length);
            return skip(at, repeat_found.length);
        }
        if (match_found.length >= 3 && worth(at, match_found) && !(at + 1 < raw_.size() && longest(at + 1).length > match_found.length + 1)) {
            match(at, match_found);
            return skip(at, match_found.length);
        }
        if (repeat_found.length == 1 && repeat_found.distance == 0) {
            short_repeat(at);
        } else {
            literal(at);
        }
        return 1;
    }

    // A short match only where its bits are fewer than its bytes' as literals, priced by the models as they stand.
    bool worth(std::size_t at, Found found) const {
        if (found.length > kPricedLength) return true;
        const auto s = static_cast<std::size_t>(state_);
        const std::size_t p = at & (kPositions - 1);
        const int as_match = price(models_.is_match[s][p], 1) + price(models_.is_repeat[s], 0) + length_price(models_.match_length, found.length, p) +
                             distance_price(found.distance, found.length);
        return as_match < literals_price(at, found.length);
    }

    int literals_price(std::size_t at, int count) const {
        int total = 0;
        int state = state_;
        for (std::size_t i = at; i < at + static_cast<std::size_t>(count); ++i) {
            total += price(models_.is_match[static_cast<std::size_t>(state)][i & (kPositions - 1)], 0);
            const unsigned before = i == 0 ? 0 : raw_[i - 1];
            const Model* models = models_.literal.data() + static_cast<std::size_t>(0x300) * (before >> (8 - kLiteralContext));
            total += state >= 7 ? matched_price(models, raw_[i], raw_[i - reps_[0] - 1]) : tree_price(models, raw_[i], 8);
            state = after_literal(state);
        }
        return total;
    }

    static int matched_price(const Model* models, unsigned byte, unsigned match_byte) {
        int total = 0;
        unsigned symbol = 1;
        int i = 7;
        for (; i >= 0; --i) {
            const unsigned b = (byte >> i) & 1;
            const unsigned match_bit = (match_byte >> i) & 1;
            total += price(models[((1 + match_bit) << 8) + symbol], b);
            symbol = (symbol << 1) | b;
            if (b != match_bit) {
                --i;
                break;
            }
        }
        for (; i >= 0; --i) {
            const unsigned b = (byte >> i) & 1;
            total += price(models[symbol], b);
            symbol = (symbol << 1) | b;
        }
        return total;
    }

    static int length_price(const LengthModels& m, int length_of, std::size_t p) {
        const auto value = static_cast<std::uint32_t>(length_of - kMinMatch);
        if (value < kLengthLow) return price(m.choice, 0) + tree_price(m.low[p].data(), value, kLengthLowBits);
        if (value < kLengthLow + kLengthMid) return price(m.choice, 1) + price(m.choice2, 0) + tree_price(m.mid[p].data(), value - kLengthLow, kLengthMidBits);
        return price(m.choice, 1) + price(m.choice2, 1) + tree_price(m.high.data(), value - kLengthLow - kLengthMid, kLengthHighBits);
    }

    int distance_price(std::uint32_t value, int length_of) const {
        const auto lengths = static_cast<std::size_t>(std::min(length_of - kMinMatch, kLengthStates - 1));
        const int slot = slot_of(value);
        const int total = tree_price(models_.slot[lengths].data(), static_cast<std::uint32_t>(slot), kSlotBits);
        if (slot < 4) return total;
        const int footer = (slot >> 1) - 1;
        const std::uint32_t base = (2u | (static_cast<std::uint32_t>(slot) & 1)) << footer;
        const std::uint32_t rest = value - base;
        if (slot < kEndSlot) return total + reverse_tree_price(models_.special.data() + base - static_cast<std::uint32_t>(slot), rest, footer);
        return total + (footer - kAlignBits) * kPriceOfDirectBit + reverse_tree_price(models_.align.data(), rest & ((1u << kAlignBits) - 1), kAlignBits);
    }

    // The places a match passes over, into the chains, after its first.
    std::size_t skip(std::size_t at, int length) {
        for (std::size_t i = at + 1; i < at + static_cast<std::size_t>(length); ++i) insert(i);
        return static_cast<std::size_t>(length);
    }

    std::uint32_t hash_at(std::size_t at) const {
        const std::uint32_t v = raw_[at] | static_cast<std::uint32_t>(raw_[at + 1]) << 8 | static_cast<std::uint32_t>(raw_[at + 2]) << 16;
        return (v * 2654435761u) >> (32 - kHashBits);
    }

    void insert(std::size_t at) {
        if (at + 3 > raw_.size()) return;
        const std::uint32_t h = hash_at(at);
        chain_[at] = head_[h];
        head_[h] = static_cast<std::uint32_t>(at);
    }

    int length_at(std::size_t at, std::uint32_t distance) const {
        const std::size_t from = at - distance - 1;
        const std::size_t most = std::min<std::size_t>(kMaxMatch, raw_.size() - at);
        std::size_t length = 0;
        while (length < most && raw_[from + length] == raw_[at + length]) ++length;
        return static_cast<int>(length);
    }

    // The longest match the chain of `at`'s three bytes holds, the nearest of equal ones.
    Found longest(std::size_t at) const {
        Found best;
        if (at + 3 > raw_.size()) return best;
        std::uint32_t candidate = head_[hash_at(at)];
        for (int depth = 0; depth < kChainDepth && candidate != kNone; ++depth, candidate = chain_[candidate]) {
            const auto length = static_cast<std::size_t>(best.length);
            if (at + length < raw_.size() && raw_[candidate + length] != raw_[at + length]) continue;
            const auto distance = static_cast<std::uint32_t>(at - candidate - 1);
            const int found = length_at(at, distance);
            if (found > best.length) best = {found, distance};
            if (found >= kMaxMatch) break;
        }
        return best;
    }

    // The longest of the four last distances' matches here; its index in `distance`.
    Found best_repeat(std::size_t at) const {
        Found best;
        for (std::uint32_t i = 0; i < 4; ++i) {
            if (reps_[i] >= at) continue;
            const int found = length_at(at, reps_[i]);
            if (found > best.length) best = {found, i};
        }
        return best;
    }

    void literal(std::size_t at) {
        out_.bit(models_.is_match[static_cast<std::size_t>(state_)][at & (kPositions - 1)], 0);
        const unsigned before = at == 0 ? 0 : raw_[at - 1];
        Model* models = models_.literal.data() + static_cast<std::size_t>(0x300) * (before >> (8 - kLiteralContext));
        const unsigned byte = raw_[at];
        unsigned symbol = 1;
        int i = 7;
        if (state_ >= 7) {
            const unsigned match_byte = raw_[at - reps_[0] - 1];
            for (; i >= 0; --i) {
                const unsigned b = (byte >> i) & 1;
                const unsigned match_bit = (match_byte >> i) & 1;
                out_.bit(models[((1 + match_bit) << 8) + symbol], b);
                symbol = (symbol << 1) | b;
                if (b != match_bit) {
                    --i;
                    break;
                }
            }
        }
        for (; i >= 0; --i) {
            const unsigned b = (byte >> i) & 1;
            out_.bit(models[symbol], b);
            symbol = (symbol << 1) | b;
        }
        state_ = after_literal(state_);
    }

    void match(std::size_t at, Found found) {
        const auto s = static_cast<std::size_t>(state_);
        out_.bit(models_.is_match[s][at & (kPositions - 1)], 1);
        out_.bit(models_.is_repeat[s], 0);
        length(models_.match_length, found.length, at);
        state_ = after_match(state_);
        distance(found.distance, found.length);
        reps_ = {found.distance, reps_[0], reps_[1], reps_[2]};
    }

    void repeat(std::size_t at, int index, int length_of) {
        const auto s = static_cast<std::size_t>(state_);
        out_.bit(models_.is_match[s][at & (kPositions - 1)], 1);
        out_.bit(models_.is_repeat[s], 1);
        if (index == 0) {
            out_.bit(models_.is_repeat0[s], 0);
            out_.bit(models_.is_repeat0_long[s][at & (kPositions - 1)], 1);
        } else {
            out_.bit(models_.is_repeat0[s], 1);
            out_.bit(models_.is_repeat1[s], index == 1 ? 0 : 1);
            if (index > 1) out_.bit(models_.is_repeat2[s], index == 3 ? 1 : 0);
            const std::uint32_t distance = reps_[static_cast<std::size_t>(index)];
            for (int i = index; i > 0; --i) reps_[static_cast<std::size_t>(i)] = reps_[static_cast<std::size_t>(i - 1)];
            reps_[0] = distance;
        }
        length(models_.repeat_length, length_of, at);
        state_ = after_repeat(state_);
    }

    void short_repeat(std::size_t at) {
        const auto s = static_cast<std::size_t>(state_);
        out_.bit(models_.is_match[s][at & (kPositions - 1)], 1);
        out_.bit(models_.is_repeat[s], 1);
        out_.bit(models_.is_repeat0[s], 0);
        out_.bit(models_.is_repeat0_long[s][at & (kPositions - 1)], 0);
        state_ = after_short_repeat(state_);
    }

    void length(LengthModels& m, int length_of, std::size_t at) {
        const std::size_t p = at & (kPositions - 1);
        const auto value = static_cast<std::uint32_t>(length_of - kMinMatch);
        if (value < kLengthLow) {
            out_.bit(m.choice, 0);
            out_.tree(m.low[p].data(), value, kLengthLowBits);
        } else if (value < kLengthLow + kLengthMid) {
            out_.bit(m.choice, 1);
            out_.bit(m.choice2, 0);
            out_.tree(m.mid[p].data(), value - kLengthLow, kLengthMidBits);
        } else {
            out_.bit(m.choice, 1);
            out_.bit(m.choice2, 1);
            out_.tree(m.high.data(), value - kLengthLow - kLengthMid, kLengthHighBits);
        }
    }

    void distance(std::uint32_t value, int length_of) {
        const auto lengths = static_cast<std::size_t>(std::min(length_of - kMinMatch, kLengthStates - 1));
        const int slot = slot_of(value);
        out_.tree(models_.slot[lengths].data(), static_cast<std::uint32_t>(slot), kSlotBits);
        if (slot < 4) return;
        const int footer = (slot >> 1) - 1;
        const std::uint32_t base = (2u | (static_cast<std::uint32_t>(slot) & 1)) << footer;
        const std::uint32_t rest = value - base;
        if (slot < kEndSlot) {
            out_.reverse_tree(models_.special.data() + base - static_cast<std::uint32_t>(slot), rest, footer);
            return;
        }
        out_.direct(rest >> kAlignBits, footer - kAlignBits);
        out_.reverse_tree(models_.align.data(), rest & ((1u << kAlignBits) - 1), kAlignBits);
    }

    const Bytes& raw_;
    std::vector<std::uint32_t> head_;
    std::vector<std::uint32_t> chain_;
    Encoder out_;
    Models models_;
    std::array<std::uint32_t, 4> reps_{};
    int state_ = 0;
};

}  // namespace

Bytes lzr_pack(const Bytes& raw) { return Packer(raw).run(); }

}  // namespace formats
