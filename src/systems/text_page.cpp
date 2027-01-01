// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "systems/text_page.hpp"

#include "core/word.hpp"

namespace systems {
namespace {

constexpr int kRows = 0xc, kRowBytes = 0x28, kPageBytes = 8000, kGlyphBytes = 0x30;

}  // namespace

void TextPage::clear() const {
    for (int plane = 0; plane < core::Planar::kPlanes; ++plane) {
        for (int i = 0; i < kPageBytes; ++i) video_.vram.at(plane, core::wrap16(s_.front_page + i)) = 0;
    }
}

// cs:0c3e. '0' to '9' come first, and from there the font goes without the two characters after them.
void TextPage::character(std::uint8_t c) {
    const auto place = core::wrap16(row_bytes_ + col_ + s_.front_page);
    ++col_;
    const bool blank = c == ' ';
    auto glyph = static_cast<std::uint8_t>(c - '0');
    if (glyph > 9) glyph = static_cast<std::uint8_t>(glyph - 2);
    const std::size_t from = static_cast<std::size_t>(glyph) * kGlyphBytes;
    for (int plane = 0; plane < core::Planar::kPlanes; ++plane) {
        for (int row = 0; row < kRows; ++row) {
            const std::size_t at = from + static_cast<std::size_t>(plane * kRows + row);
            const std::uint8_t bits = blank || at >= video_.fonts.size() ? std::uint8_t{0} : video_.fonts[at];
            video_.vram.at(plane, core::wrap16(place + row * kRowBytes)) = bits;
        }
    }
}

void TextPage::text(std::uint16_t from) {
    for (std::uint16_t at = from; data_.byte(at) != 0; at = core::wrap16(at + 1)) character(data_.byte(at));
}

void TextPage::number(std::uint16_t value) {
    bool started = false;
    for (std::uint16_t unit = 10000; unit != 0; unit = static_cast<std::uint16_t>(unit / 10)) {
        const auto digit = static_cast<std::uint8_t>(value / unit);
        value = static_cast<std::uint16_t>(value - digit * unit);
        started = started || digit != 0 || unit == 1;
        character(started ? static_cast<std::uint8_t>('0' + digit) : std::uint8_t{' '});
    }
}

}  // namespace systems
