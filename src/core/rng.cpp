// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "core/rng.hpp"

namespace core {

std::uint16_t Rng::next() {
    const std::uint16_t added = static_cast<std::uint16_t>(value + 0x9248);
    value = static_cast<std::uint16_t>((added >> 3) | (added << 13));
    return value;
}

}  // namespace core
