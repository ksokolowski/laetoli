// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
// The three packed-file formats the program's loader at cs:107b tells apart by header.
#pragma once

#include <cstddef>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace formats {

using Bytes = std::vector<std::uint8_t>;

struct BadFile : std::runtime_error {
    using std::runtime_error::runtime_error;
};

enum class Packing { Lzw, Lz, Huffman };

// A little-endian word, or BadFile past the end.
std::uint16_t word_at(const Bytes& in, std::size_t at);

// As the loader decides: cs:10c7 tests word 0 for the LZ tag, cs:10cf its high byte for LZW.
Packing packing_of(const Bytes& in);

Bytes unpack_lzw(const Bytes& in);                         // cs:1208: 9 to 12 bit codes
Bytes unpack_lz(const Bytes& in);                          // cs:1414
Bytes unpack_lz_stream(const Bytes& in, std::size_t start);  // the stream alone, from cs:14d8
Bytes unpack_huffman(const Bytes& in);                     // cs:10d7: a stored tree, run-length symbols
Bytes unpack(const Bytes& in);

}  // namespace formats
