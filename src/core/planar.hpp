// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace core {

// VGA memory in mode 0Dh as what it holds: four planes of 64 KB. What the program does through the card's latches and
// write modes is said here as what it amounts to, so nothing above keeps the card's registers.
class Planar {
public:
    static constexpr int kPlanes = 4;
    static constexpr std::size_t kPlaneBytes = 0x10000;

    std::uint8_t& at(int plane, std::uint16_t offset) { return bytes_[static_cast<std::size_t>(plane) * kPlaneBytes + offset]; }
    std::uint8_t at(int plane, std::uint16_t offset) const { return bytes_[static_cast<std::size_t>(plane) * kPlaneBytes + offset]; }
    std::uint8_t* data() { return bytes_.data(); }
    const std::uint8_t* data() const { return bytes_.data(); }

    // A byte of all planes to another place: a read and a write in write mode 1.
    void copy_all_planes(std::uint16_t to, std::uint16_t from) {
        for (int p = 0; p < kPlanes; ++p) at(p, to) = at(p, from);
    }
    // Function select AND, with a full map mask.
    void and_all_planes(std::uint16_t offset, std::uint8_t mask) {
        for (int p = 0; p < kPlanes; ++p) at(p, offset) &= mask;
    }
    void or_word(int plane, std::uint16_t offset, std::uint16_t value) {
        at(plane, offset) |= static_cast<std::uint8_t>(value);
        at(plane, static_cast<std::uint16_t>(offset + 1)) |= static_cast<std::uint8_t>(value >> 8);
    }

private:
    std::array<std::uint8_t, static_cast<std::size_t>(kPlanes) * kPlaneBytes> bytes_{};
};

// What reaches the screen: colour indices, always 320 by 200.
struct IndexedFrame {
    static constexpr int kWidth = 320;
    static constexpr int kHeight = 200;
    std::array<std::uint8_t, static_cast<std::size_t>(kWidth) * kHeight> pixels{};
};

}  // namespace core
