// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string>

namespace core {

// SHA-256 fed in pieces, so a long run's pages needn't all be kept to be hashed.
class Sha256 {
public:
    void add(const std::uint8_t* data, std::size_t size);
    std::string hex() const;  // lower case; adding more after it goes on from where it was

private:
    std::array<std::uint32_t, 8> h_ = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    std::array<std::uint8_t, 64> block_{};
    std::size_t in_block_ = 0;
    std::uint64_t size_ = 0;
};

// Lower-case hex.
std::string sha256_hex(const std::uint8_t* data, std::size_t size);

}  // namespace core
