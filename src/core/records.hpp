// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <array>
#include <cstdint>

namespace core {

// The entities and level records, in the program's layout and addressed by their data segment offsets. They point at each other by
// those offsets, and fields overlap by kind, so a clean pass can type them once what each kind means is settled.
class Records {
public:
    std::uint8_t b(std::uint16_t at) const { return bytes_[at]; }
    std::uint16_t w(std::uint16_t at) const { return static_cast<std::uint16_t>(bytes_[at] | bytes_[static_cast<std::uint16_t>(at + 1)] << 8); }
    void set_b(std::uint16_t at, std::uint8_t v) { bytes_[at] = v; }
    void set_w(std::uint16_t at, std::uint16_t v) {
        bytes_[at] = static_cast<std::uint8_t>(v);
        bytes_[static_cast<std::uint16_t>(at + 1)] = static_cast<std::uint8_t>(v >> 8);
    }
    std::uint8_t* data() { return bytes_.data(); }
    const std::uint8_t* data() const { return bytes_.data(); }

private:
    std::array<std::uint8_t, 0x10000> bytes_{};
};

}  // namespace core
