// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "core/program_layout.hpp"

#include <algorithm>
#include <array>
#include <cstdint>

namespace core {
namespace {

constexpr std::size_t kCdProgramBytes = 88046;
constexpr std::ptrdiff_t kCdDataSegment = 0xa450;
constexpr int kDataBytes = static_cast<int>(kProgramBytes) - static_cast<int>(kDataSegmentInProgram);

// Every address below is GOG's. A piece runs to the next, and the CD's has it that many bytes further on.
struct Piece {
    int at;
    int moved;
};
constexpr std::array<Piece, 9> kPieces{{{0, 0}, {0x9a5, 296}, {0xb5a, 298}, {0xbcb, 306}, {0xe67, 330}, {0xe70, 333}, {0x10c0, 331}, {0x10c6, 497}, {0x28ad, 498}}};

// Words that hold an address: how many from the first, and how far apart.
struct Words {
    int at;
    int count;
    int apart;
};
constexpr std::array<Words, 13> kDataAddresses{{{0x2d00, 16, 2}, {0x2d40, 16, 2}, {0x6bc2, 1, 2}, {0x78c4, 1, 2}, {0x7b04, 4, 5}, {0x7cdf, 9, 2}, {0x7cff, 4, 2},
                                                {0x7d1f, 2, 2}, {0x7d25, 5, 2}, {0xa3ff, 1, 2}, {0xa4f7, 2, 2}, {0xa4fd, 5, 4}, {0xa517, 1, 2}}};
constexpr int kRowsAt = 0xa57b, kRows = 19, kRowBytes = 20, kRowAddresses = 5;  // rows that each start with addresses
// Addresses of code, which moved by one amount in each part of the program.
constexpr Words kMusicEffects{0xb64, 16, 2};
constexpr int kMusicEffectsMoved = 147;
constexpr std::array<Words, 4> kCodeAddresses{{{0x79ec, 2, 2}, {0x7d2f, 9, 2}, {0x7d6f, 8, 2}, {0x7d95, 13, 2}}};
constexpr int kCodeMoved = 96;

constexpr int kPeriods = 0xe75, kSteps = 0xebd, kNotes = 36;

int word(const formats::Bytes& data, int at) { return data[static_cast<std::size_t>(at)] | data[static_cast<std::size_t>(at) + 1] << 8; }
void set_word(formats::Bytes& data, int at, int value) {
    data[static_cast<std::size_t>(at)] = static_cast<std::uint8_t>(value & 0xff);
    data[static_cast<std::size_t>(at) + 1] = static_cast<std::uint8_t>(value >> 8 & 0xff);
}

// How far on the CD's has what's at this address of its own.
int moved_at(int cd_address) {
    int moved = 0;
    for (const Piece& piece : kPieces) {
        if (cd_address >= piece.at + piece.moved) moved = piece.moved;
    }
    return moved;
}

void put_data_addresses(formats::Bytes& data, const Words& words) {
    for (int i = 0; i < words.count; ++i) {
        const int at = words.at + i * words.apart;
        set_word(data, at, word(data, at) - moved_at(word(data, at)));
    }
}

void put_code_addresses(formats::Bytes& data, const Words& words, int moved) {
    for (int i = 0; i < words.count; ++i) set_word(data, words.at + i * words.apart, word(data, words.at + i * words.apart) - moved);
}

// The CD's mixes at twice GOG's rate, so its steps through a sample are half as long. GOG's come from the periods beside them, the NTSC
// Amiga's clock over a rate of 8363, in 256ths, less a whole one; its first is one under that.
void put_note_steps(formats::Bytes& data) {
    for (int note = 0; note < kNotes; ++note) {
        const int period = word(data, kPeriods + note * 2);
        set_word(data, kSteps + note * 2, 3579545 * 256 / (period * 8363) - 256 - (note == 0 ? 1 : 0));
    }
}

}  // namespace

formats::Bytes in_gog_layout(const formats::Bytes& cd_program) {
    if (cd_program.size() != kCdProgramBytes) throw formats::BadFile("not the program it should be");
    const auto cd_data = cd_program.begin() + kCdDataSegment;
    formats::Bytes data(static_cast<std::size_t>(kDataBytes));
    for (std::size_t i = 0; i < kPieces.size(); ++i) {
        const int end = i + 1 < kPieces.size() ? kPieces[i + 1].at : kDataBytes;
        std::copy(cd_data + kPieces[i].at + kPieces[i].moved, cd_data + end + kPieces[i].moved, data.begin() + kPieces[i].at);
    }
    for (const Words& words : kDataAddresses) put_data_addresses(data, words);
    for (int row = 0; row < kRows; ++row) put_data_addresses(data, {kRowsAt + row * kRowBytes, kRowAddresses, 2});
    put_code_addresses(data, kMusicEffects, kMusicEffectsMoved);
    for (const Words& words : kCodeAddresses) put_code_addresses(data, words, kCodeMoved);
    put_note_steps(data);

    formats::Bytes program(kProgramBytes);
    std::copy(data.begin(), data.end(), program.begin() + kDataSegmentInProgram);
    return program;
}

}  // namespace core
