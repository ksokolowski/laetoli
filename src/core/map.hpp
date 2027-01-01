// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstdint>

namespace core {

// The level's map: one byte a tile, 256 to a row, in a segment of its own. Offsets wrap at 64 KB, and some reads rely on it.
class MapView {
public:
    explicit MapView(std::uint8_t* segment) : map_(segment) {}

    std::uint8_t at(std::uint16_t offset) const { return map_[offset]; }
    void set(std::uint16_t offset, std::uint8_t tile) { map_[offset] = tile; }

private:
    std::uint8_t* map_;
};

}  // namespace core
