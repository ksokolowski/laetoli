// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace core {

// Whether two runs of bytes are the same, eight at a time. The armhf build's library compares a byte at a time: on the A12, == on
// a 64 KB backdrop took half a millisecond, and on the sprites' 256 KB as long as a sprite read.
inline bool same_bytes(const void* a, const void* b, std::size_t size) {
    const auto* x = static_cast<const std::uint8_t*>(a);
    const auto* y = static_cast<const std::uint8_t*>(b);
    std::size_t i = 0;
    for (; i + 8 <= size; i += 8) {
        std::uint64_t u = 0;
        std::uint64_t v = 0;
        std::memcpy(&u, x + i, sizeof u);
        std::memcpy(&v, y + i, sizeof v);
        if (u != v) return false;
    }
    for (; i < size; ++i) {
        if (x[i] != y[i]) return false;
    }
    return true;
}

template <typename T>
bool same_bytes(const std::vector<T>& a, const std::vector<T>& b) {
    return a.size() == b.size() && same_bytes(a.data(), b.data(), a.size() * sizeof(T));
}

}  // namespace core
