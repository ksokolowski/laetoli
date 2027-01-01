// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstddef>

namespace presentation {

// How many bytes of upscaled parts Enhanced may keep: a quarter of the memory free when first asked, between 24 MB and 96 MB, and
// 96 MB where that can't be read. LAETOLI_KEPT_MB overrides it, for a check or a measurement.
std::size_t kept_budget();

// The same from a number of free bytes, 0 for unknown.
std::size_t kept_budget_of(std::size_t free_bytes);

}  // namespace presentation
