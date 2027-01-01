// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
// LZR, the engine's own packing, for the save file: LZ77 matches over the whole input, coded with an adaptive binary range coder
// after LZMA's public specification (lzr_coder.hpp). The stream has no header and no end: whoever stores it stores the size it
// unpacks to, as the save's header does.
#pragma once

#include <cstddef>
#include <cstdint>

#include "formats/sqz.hpp"

namespace formats {

// `raw` packed. The same bytes in, the same stream out, on every machine.
Bytes lzr_pack(const Bytes& raw);

// The `size` bytes a stream lzr_pack made unpacks to. BadFile if it points before its own start, or ends before or after the
// bytes it read to give them; damaged otherwise, it gives `size` bytes of something else, which the caller's sum tells apart.
Bytes lzr_unpack(const std::uint8_t* in, std::size_t in_size, std::size_t size);

}  // namespace formats
