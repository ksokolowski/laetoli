// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstdint>

namespace core {

// The tables in the player's program, read where they lie. None is held in this source.
class ProgramData {
public:
    explicit ProgramData(const std::uint8_t* data_segment) : data_(data_segment) {}

    std::uint8_t byte(std::uint16_t at) const { return data_[at]; }
    std::uint16_t word(std::uint16_t at) const {
        return static_cast<std::uint16_t>(data_[at] | data_[static_cast<std::uint16_t>(at + 1)] << 8);
    }

private:
    const std::uint8_t* data_;
};

}  // namespace core
