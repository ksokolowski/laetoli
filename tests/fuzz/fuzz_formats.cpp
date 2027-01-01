// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
// The decoders, on what a damaged file might hold. BadFile is the answer they're meant to give, and anything else a sanitizer sees is a bug.
// And LZR both ways: any bytes packed unpack to themselves.
#include <algorithm>
#include <cstddef>
#include <cstdint>

#include "formats/lzr.hpp"
#include "formats/sqz.hpp"

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    const formats::Bytes in(data, data + size);
    const auto attempt = [&in](auto unpacker) {
        try {
            unpacker(in);
        } catch (const formats::BadFile&) {
        }
    };
    attempt([](const formats::Bytes& bytes) { return formats::unpack(bytes); });
    attempt([](const formats::Bytes& bytes) { return formats::unpack_lzw(bytes); });
    attempt([](const formats::Bytes& bytes) { return formats::unpack_lz(bytes); });
    attempt([](const formats::Bytes& bytes) { return formats::unpack_huffman(bytes); });
    attempt([](const formats::Bytes& bytes) {  // the first two bytes the size asked for, the rest a stream
        const std::size_t want = bytes.size() < 2 ? 0 : (bytes[0] | static_cast<std::size_t>(bytes[1]) << 8);
        const std::size_t from = std::min<std::size_t>(2, bytes.size());
        return formats::lzr_unpack(bytes.data() + from, bytes.size() - from, want);
    });
    const formats::Bytes packed = formats::lzr_pack(in);
    if (formats::lzr_unpack(packed.data(), packed.size(), in.size()) != in) __builtin_trap();
    return 0;
}
