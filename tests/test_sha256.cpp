// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "core/sha256.hpp"

#include <algorithm>
#include <string>

#include "doctest.h"

TEST_CASE("SHA-256 of the published test vectors") {
    const auto hash = [](const std::string& text) { return core::sha256_hex(reinterpret_cast<const std::uint8_t*>(text.data()), text.size()); };
    CHECK(hash("") == "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
    CHECK(hash("abc") == "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
    CHECK(hash(std::string(56, 'a')) == "b35439a4ac6f0948b6d6f9e3c6af0f5f590ce20f1bde7090ef7970686ec6738a");
}

TEST_CASE("SHA-256 fed in pieces is the same as all at once") {
    std::string text;
    for (int i = 0; i < 1000; ++i) text += static_cast<char>('a' + i % 26);
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(text.data());
    for (const std::size_t piece : {std::size_t{1}, std::size_t{7}, std::size_t{63}, std::size_t{64}, std::size_t{65}, std::size_t{999}}) {
        CAPTURE(piece);
        core::Sha256 hash;
        for (std::size_t at = 0; at < text.size(); at += piece) hash.add(bytes + at, std::min(piece, text.size() - at));
        CHECK(hash.hex() == core::sha256_hex(bytes, text.size()));
    }
    core::Sha256 more;
    more.add(bytes, 3);
    CHECK(more.hex() == core::sha256_hex(bytes, 3));
    more.add(bytes + 3, 5);  // going on after a look
    CHECK(more.hex() == core::sha256_hex(bytes, 8));
}
