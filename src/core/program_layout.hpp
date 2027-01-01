// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstddef>

#include "formats/sqz.hpp"

namespace core {

// GOG's program as unpacked, the layout every address in the engine is in.
constexpr std::size_t kProgramBytes = 87452;
constexpr std::ptrdiff_t kDataSegmentInProgram = 0xa3f0;

// The 1995 CD's program holds the same data as GOG's, moved. This puts it where GOG's has it, with zeros for the code, which the
// engine doesn't read. BadFile if it isn't that program's size.
formats::Bytes in_gog_layout(const formats::Bytes& cd_program);

}  // namespace core
