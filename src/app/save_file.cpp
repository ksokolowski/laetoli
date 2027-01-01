// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "app/save_file.hpp"

#include <algorithm>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <type_traits>

#include "app/settings.hpp"
#include "formats/lzr.hpp"
#include "core/planar.hpp"
#include "systems/level.hpp"

namespace app {
namespace {

constexpr std::uint32_t kMagic = 0x5345414c;  // "LAES"
constexpr std::uint32_t kVersion = 5;  // 3: the card and the map as differences from the level as read; 4: packed by LZR; 5: no padding
constexpr std::size_t kCardBytes = static_cast<std::size_t>(core::Planar::kPlanes) * core::Planar::kPlaneBytes;
constexpr std::size_t kMapBytes = 0x10000;
constexpr std::size_t kMostCells = 0x10000;  // a list longer than this isn't a save's

using Bytes = std::vector<std::uint8_t>;

void put32(Bytes& out, std::uint32_t v) {
    for (int shift = 0; shift < 32; shift += 8) out.push_back(static_cast<std::uint8_t>(v >> shift));
}
void put_bytes(Bytes& out, const std::uint8_t* from, std::size_t count) { out.insert(out.end(), from, from + count); }
// A struct as its bytes: none of them padding, which would be whatever memory held, so a save would differ for the same game.
template <class T>
void put_plain(Bytes& out, const T& value) {
    static_assert(std::is_trivially_copyable_v<T>);
    static_assert(std::has_unique_object_representations_v<T>, "padding in a struct a save writes: name it, kept at zero, or write its fields");
    const auto* from = reinterpret_cast<const std::uint8_t*>(&value);  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): a plain value as its bytes
    put_bytes(out, from, sizeof(T));
}
// The bar's values field by field: as a struct it has padding, and tests build it by its fields' order.
void put_status(Bytes& out, const core::StatusShown& s) {
    put32(out, static_cast<std::uint32_t>(s.lives));
    const auto score = static_cast<std::uint64_t>(s.score);
    put32(out, static_cast<std::uint32_t>(score));
    put32(out, static_cast<std::uint32_t>(score >> 32));
    put32(out, static_cast<std::uint32_t>(s.energy));
    put32(out, static_cast<std::uint32_t>(s.letters));
    put_bytes(out, s.score_glyphs.data(), s.score_glyphs.size());
}
void put_list(Bytes& out, const Bytes& list) {
    put32(out, static_cast<std::uint32_t>(list.size()));
    put_bytes(out, list.data(), list.size());
}

// Reads that stop at the end: once one has failed, the rest do.
class Reader {
public:
    explicit Reader(const Bytes& from) : from_(from) {}
    bool ok() const { return ok_; }
    bool at_end() const { return ok_ && at_ == from_.size(); }
    std::uint32_t get32() {
        std::uint32_t v = 0;
        if (!has(4)) return 0;
        for (int i = 0; i < 4; ++i) v |= static_cast<std::uint32_t>(from_[at_ + static_cast<std::size_t>(i)]) << (8 * i);
        at_ += 4;
        return v;
    }
    template <class T>
    void get_plain(T& value) {
        static_assert(std::is_trivially_copyable_v<T>);
        if (!has(sizeof(T))) return;
        std::memcpy(&value, from_.data() + at_, sizeof(T));
        at_ += sizeof(T);
    }
    Bytes get_bytes(std::size_t count) {
        if (!has(count)) return {};
        Bytes out(from_.begin() + static_cast<std::ptrdiff_t>(at_), from_.begin() + static_cast<std::ptrdiff_t>(at_ + count));
        at_ += count;
        return out;
    }
    Bytes get_list(std::size_t most) {
        const std::uint32_t count = get32();
        if (count > most) ok_ = false;
        return get_bytes(count);
    }

private:
    bool has(std::size_t count) {
        if (ok_ && count > from_.size() - at_) ok_ = false;
        return ok_;
    }

    const Bytes& from_;
    std::size_t at_ = 0;
    bool ok_ = true;
};

std::uint32_t sum_of(const Bytes& bytes) {
    std::uint32_t hash = 0x811c9dc5;
    for (const std::uint8_t byte : bytes) hash = (hash ^ byte) * 0x01000193;
    return hash;
}

// Packed by the engine's own LZR (formats/lzr.hpp), which gives `size` bytes or BadFile, nothing past either; the sum tells the rest.
Bytes packed(const Bytes& raw) { return formats::lzr_pack(raw); }

bool unpacked(const Bytes& from, std::size_t start, std::size_t size, Bytes& out) {
    if (start > from.size()) return false;
    try {
        out = formats::lzr_unpack(from.data() + start, from.size() - start, size);
    } catch (const formats::BadFile&) {
        return false;
    }
    return out.size() == size;
}

Bytes payload_of(const SaveData& d) {
    Bytes out;
    put32(out, static_cast<std::uint32_t>(sizeof(core::GameState)));
    put32(out, static_cast<std::uint32_t>(d.level));
    put32(out, static_cast<std::uint32_t>(d.entered));
    put_plain(out, d.state);
    put32(out, static_cast<std::uint32_t>(d.wall_cells.size()));
    for (const core::SavedCells& block : d.wall_cells) {
        put32(out, block.at);
        put32(out, block.width);
        put32(out, block.rows);
        put_list(out, block.cells);
    }
    put_list(out, d.palette_now);
    put_list(out, d.card);
    put_plain(out, d.cells);
    put_status(out, d.status);
    put_list(out, d.map);
    out.push_back(d.variant);
    return out;
}

std::optional<SaveData> data_of(const Bytes& payload) {
    Reader in(payload);
    if (in.get32() != sizeof(core::GameState)) return std::nullopt;  // another build's layout
    SaveData d;
    d.level = static_cast<int>(in.get32());
    d.entered = static_cast<int>(in.get32());
    in.get_plain(d.state);
    const std::uint32_t blocks = in.get32();
    if (blocks > kMostCells) return std::nullopt;
    for (std::uint32_t i = 0; i < blocks && in.ok(); ++i) {
        core::SavedCells block;
        block.at = static_cast<std::uint16_t>(in.get32());
        block.width = static_cast<std::uint8_t>(in.get32());
        block.rows = static_cast<std::uint8_t>(in.get32());
        block.cells = in.get_list(kMostCells);
        d.wall_cells.push_back(std::move(block));
    }
    d.palette_now = in.get_list(0x300);
    d.card = in.get_list(kCardBytes);
    in.get_plain(d.cells);
    d.status.lives = static_cast<int>(in.get32());
    const std::uint64_t score_low = in.get32();
    d.status.score = static_cast<std::int64_t>(score_low | static_cast<std::uint64_t>(in.get32()) << 32);
    d.status.energy = static_cast<int>(in.get32());
    d.status.letters = static_cast<int>(in.get32());
    in.get_plain(d.status.score_glyphs);
    d.map = in.get_list(kMapBytes);
    const Bytes last = in.get_bytes(1);
    if (!in.at_end() || d.card.size() != kCardBytes || d.map.size() != kMapBytes || !systems::Level::exists(d.level) || (d.entered != -1 && !systems::Level::exists(d.entered))) return std::nullopt;
    d.variant = last[0];
    return d;
}

}  // namespace

Bytes save_bytes(const SaveData& data) {
    const Bytes payload = payload_of(data);
    Bytes out;
    put32(out, kMagic);
    put32(out, kVersion);
    put32(out, static_cast<std::uint32_t>(payload.size()));
    put32(out, sum_of(payload));
    const Bytes body = packed(payload);
    put_bytes(out, body.data(), body.size());
    return out;
}

std::optional<SaveData> save_from(const Bytes& bytes) {
    constexpr std::size_t kHeader = 16, kMostPayload = 4u << 20;
    Reader in(bytes);
    if (in.get32() != kMagic || in.get32() != kVersion) return std::nullopt;
    const std::uint32_t size = in.get32();
    const std::uint32_t sum = in.get32();
    if (!in.ok() || size > kMostPayload) return std::nullopt;
    Bytes payload;
    if (!unpacked(bytes, kHeader, size, payload) || sum_of(payload) != sum) return std::nullopt;
    return data_of(payload);
}

std::string save_path() {
    const std::filesystem::path settings(settings_path());
    return (settings.parent_path() / "saves" / "quicksave.sav").string();
}

bool write_save(const std::string& path, const SaveData& data) {
    std::error_code error;
    const std::filesystem::path file(path);
    if (file.has_parent_path()) std::filesystem::create_directories(file.parent_path(), error);
    const Bytes bytes = save_bytes(data);
    const std::string part = path + ".part";  // whole, or the one before
    {
        std::ofstream out(part, std::ios::binary | std::ios::trunc);
        out.write(reinterpret_cast<const char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));  // NOLINT(cppcoreguidelines-pro-type-reinterpret-cast): bytes to a stream
        if (!out) return false;
    }
    std::filesystem::rename(part, file, error);
    return !error;
}

std::optional<SaveData> read_save(const std::string& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) return std::nullopt;
    const Bytes bytes((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    return save_from(bytes);
}

SaveOnDisk save_on_disk(const std::string& path) {
    std::error_code error;
    if (!std::filesystem::exists(path, error)) return SaveOnDisk::None;
    return read_save(path).has_value() ? SaveOnDisk::Readable : SaveOnDisk::Unreadable;
}

}  // namespace app
