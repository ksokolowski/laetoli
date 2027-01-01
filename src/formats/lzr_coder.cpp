// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "formats/lzr_coder.hpp"

#include <algorithm>

namespace formats::lzr {
namespace {

constexpr std::uint32_t kWhole = 1u << kModelBits;

template <std::size_t N>
void halves(std::array<Model, N>& models) {
    models.fill(kHalf);
}

template <std::size_t N, std::size_t M>
void halves(std::array<std::array<Model, N>, M>& models) {
    for (auto& row : models) row.fill(kHalf);
}

constexpr int kPriceShift = 4;  // sixteenths of a bit
constexpr int kBuckets = static_cast<int>(kWhole >> kPriceShift);

// -log2 of each bucket's middle probability, by squaring: each squaring doubles the log, and the bits shifted off to keep the
// square under 2^16 are its whole part. Integers only, so every compiler gives the same table.
std::array<int, kBuckets> price_table() {
    std::array<int, kBuckets> table{};
    for (int i = 0; i < kBuckets; ++i) {
        std::uint32_t w = (static_cast<std::uint32_t>(i) << kPriceShift) + (1u << (kPriceShift - 1));
        int bits = 0;
        for (int cycle = 0; cycle < kPriceShift; ++cycle) {
            w *= w;
            bits <<= 1;
            while (w >= (1u << 16)) {
                w >>= 1;
                ++bits;
            }
        }
        table[static_cast<std::size_t>(i)] = (kModelBits << kPriceShift) - 15 - bits;
    }
    return table;
}

}  // namespace

int price(Model model, unsigned value) {
    static const std::array<int, kBuckets> table = price_table();
    const std::uint32_t p = value == 0 ? model : kWhole - model;
    return table[p >> kPriceShift];
}

int tree_price(const Model* models, std::uint32_t value, int count) {
    int total = 0;
    std::uint32_t at = 1;
    for (int i = count - 1; i >= 0; --i) {
        const unsigned b = (value >> i) & 1;
        total += price(models[at], b);
        at = (at << 1) | b;
    }
    return total;
}

int reverse_tree_price(const Model* models, std::uint32_t value, int count) {
    int total = 0;
    std::uint32_t at = 1;
    for (int i = 0; i < count; ++i) {
        const unsigned b = (value >> i) & 1;
        total += price(models[at], b);
        at = (at << 1) | b;
    }
    return total;
}

LengthModels::LengthModels() {
    halves(low);
    halves(mid);
    halves(high);
}

Models::Models() : literal(static_cast<std::size_t>(0x300) << kLiteralContext, kHalf) {
    halves(is_match);
    halves(is_repeat);
    halves(is_repeat0);
    halves(is_repeat0_long);
    halves(is_repeat1);
    halves(is_repeat2);
    halves(slot);
    halves(special);
    halves(align);
}

void Encoder::bit(Model& model, unsigned value) {
    const std::uint32_t bound = (range_ >> kModelBits) * model;
    if (value == 0) {
        range_ = bound;
        model = static_cast<Model>(model + ((kWhole - model) >> kMoveBits));
    } else {
        low_ += bound;
        range_ -= bound;
        model = static_cast<Model>(model - (model >> kMoveBits));
    }
    while (range_ < kTop) {
        range_ <<= 8;
        shift_low();
    }
}

void Encoder::direct(std::uint32_t value, int count) {
    for (int i = count - 1; i >= 0; --i) {
        range_ >>= 1;
        if (((value >> i) & 1) != 0) low_ += range_;
        while (range_ < kTop) {
            range_ <<= 8;
            shift_low();
        }
    }
}

void Encoder::tree(Model* models, std::uint32_t value, int count) {
    std::uint32_t at = 1;
    for (int i = count - 1; i >= 0; --i) {
        const unsigned b = (value >> i) & 1;
        bit(models[at], b);
        at = (at << 1) | b;
    }
}

void Encoder::reverse_tree(Model* models, std::uint32_t value, int count) {
    std::uint32_t at = 1;
    for (int i = 0; i < count; ++i) {
        const unsigned b = (value >> i) & 1;
        bit(models[at], b);
        at = (at << 1) | b;
    }
}

// The top byte waits in cache_, with the 0xff bytes after it, until it's known no carry can reach it.
void Encoder::shift_low() {
    if (static_cast<std::uint32_t>(low_) < 0xff000000u || (low_ >> 32) != 0) {
        const auto carry = static_cast<std::uint8_t>(low_ >> 32);
        std::uint8_t byte = cache_;
        do {
            out_.push_back(static_cast<std::uint8_t>(byte + carry));
            byte = 0xff;
        } while (--cache_size_ != 0);
        cache_ = static_cast<std::uint8_t>(low_ >> 24);
    }
    ++cache_size_;
    low_ = (low_ & 0x00ffffffu) << 8;
}

std::vector<std::uint8_t> Encoder::finish() {
    for (int i = 0; i < 5; ++i) shift_low();
    return std::move(out_);
}

Decoder::Decoder(const std::uint8_t* in, std::size_t size) : in_(in), size_(size) {
    for (int i = 0; i < 5; ++i) code_ = (code_ << 8) | next();
}

void Decoder::normalise() {
    while (range_ < kTop) {
        range_ <<= 8;
        code_ = (code_ << 8) | next();
    }
}

unsigned Decoder::bit(Model& model) {
    const std::uint32_t bound = (range_ >> kModelBits) * model;
    unsigned value = 0;
    if (code_ < bound) {
        range_ = bound;
        model = static_cast<Model>(model + ((kWhole - model) >> kMoveBits));
    } else {
        code_ -= bound;
        range_ -= bound;
        model = static_cast<Model>(model - (model >> kMoveBits));
        value = 1;
    }
    normalise();
    return value;
}

std::uint32_t Decoder::direct(int count) {
    std::uint32_t value = 0;
    for (int i = 0; i < count; ++i) {
        range_ >>= 1;
        unsigned b = 0;
        if (code_ >= range_) {
            code_ -= range_;
            b = 1;
        }
        value = (value << 1) | b;
        normalise();
    }
    return value;
}

std::uint32_t Decoder::tree(Model* models, int count) {
    std::uint32_t at = 1;
    for (int i = 0; i < count; ++i) at = (at << 1) | bit(models[at]);
    return at - (1u << count);
}

std::uint32_t Decoder::reverse_tree(Model* models, int count) {
    std::uint32_t at = 1;
    std::uint32_t value = 0;
    for (int i = 0; i < count; ++i) {
        const unsigned b = bit(models[at]);
        at = (at << 1) | b;
        value |= b << i;
    }
    return value;
}

}  // namespace formats::lzr
