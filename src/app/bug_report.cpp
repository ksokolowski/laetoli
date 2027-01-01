// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "app/bug_report.hpp"

#include <array>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <vector>

#include "core/build_id.hpp"
#include "core/places.hpp"
#include "presentation/enhance/cpu_kernels.hpp"

namespace app {
namespace {

constexpr int kDacScale = 4;

std::uint32_t crc_of(const std::vector<std::uint8_t>& bytes) {
    std::uint32_t crc = 0xffffffffU;
    for (const std::uint8_t byte : bytes) {
        crc ^= byte;
        for (int bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ ((crc & 1U) != 0 ? 0xedb88320U : 0U);
    }
    return ~crc;
}

void put_big_endian(std::vector<std::uint8_t>& out, std::uint32_t value) {
    for (int shift = 24; shift >= 0; shift -= 8) out.push_back(static_cast<std::uint8_t>(value >> shift));
}

void put_chunk(std::vector<std::uint8_t>& file, const std::array<char, 4>& name, const std::vector<std::uint8_t>& data) {
    put_big_endian(file, static_cast<std::uint32_t>(data.size()));
    std::vector<std::uint8_t> named(name.begin(), name.end());
    named.insert(named.end(), data.begin(), data.end());
    file.insert(file.end(), named.begin(), named.end());
    put_big_endian(file, crc_of(named));
}

// Deflate's stored blocks, in zlib's wrapping: nothing to link, and a screen's small.
std::vector<std::uint8_t> stored_zlib(const std::vector<std::uint8_t>& raw) {
    constexpr std::size_t kMostInABlock = 0xffff;
    std::vector<std::uint8_t> out{0x78, 0x01};
    std::uint32_t a = 1;
    std::uint32_t b = 0;
    for (std::size_t at = 0; at < raw.size(); at += kMostInABlock) {
        const std::size_t count = std::min(kMostInABlock, raw.size() - at);
        out.push_back(at + count == raw.size() ? 1 : 0);
        out.push_back(static_cast<std::uint8_t>(count));
        out.push_back(static_cast<std::uint8_t>(count >> 8));
        out.push_back(static_cast<std::uint8_t>(~count));
        out.push_back(static_cast<std::uint8_t>(~count >> 8));
        for (std::size_t i = at; i < at + count; ++i) {
            out.push_back(raw[i]);
            a = (a + raw[i]) % 65521;
            b = (b + a) % 65521;
        }
    }
    put_big_endian(out, b << 16 | a);
    return out;
}

void write_png_file(const std::string& path, int width, int height, const std::vector<std::uint8_t>& raw, std::uint8_t colour_type) {
    std::vector<std::uint8_t> file{0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a};
    std::vector<std::uint8_t> head;
    put_big_endian(head, static_cast<std::uint32_t>(width));
    put_big_endian(head, static_cast<std::uint32_t>(height));
    head.insert(head.end(), {8, colour_type, 0, 0, 0});
    put_chunk(file, {'I', 'H', 'D', 'R'}, head);
    put_chunk(file, {'I', 'D', 'A', 'T'}, stored_zlib(raw));
    put_chunk(file, {'I', 'E', 'N', 'D'}, {});
    std::ofstream out(path, std::ios::binary);
    out.write(reinterpret_cast<const char*>(file.data()), static_cast<std::streamsize>(file.size()));
}

}  // namespace

bool write_png_rgba(const std::string& path, const presentation::Picture& picture) {
    constexpr std::uint8_t kRgba = 6;
    std::vector<std::uint8_t> raw;
    const auto row = static_cast<std::size_t>(picture.width) * 4;
    for (std::size_t y = 0; y < static_cast<std::size_t>(picture.height); ++y) {
        raw.push_back(0);
        raw.insert(raw.end(), picture.rgba.begin() + static_cast<std::ptrdiff_t>(y * row), picture.rgba.begin() + static_cast<std::ptrdiff_t>((y + 1) * row));
    }
    write_png_file(path, picture.width, picture.height, raw, kRgba);
    return std::ifstream(path).good();
}

bool write_png(const std::string& path, const core::IndexedFrame& frame, const std::vector<std::uint8_t>& palette, const std::uint32_t* overlay) {
    constexpr int kWidth = core::IndexedFrame::kWidth, kHeight = core::IndexedFrame::kHeight;
    std::vector<std::uint8_t> raw;
    raw.reserve(static_cast<std::size_t>(kHeight) * (1 + 3 * static_cast<std::size_t>(kWidth)));
    const std::uint8_t mask = palette.size() > 48 ? 0xff : 0xf;
    const auto colour_byte = [&](std::size_t at) { return at < palette.size() ? static_cast<std::uint8_t>(palette[at] * kDacScale) : std::uint8_t{0}; };
    for (std::size_t i = 0; i < frame.pixels.size(); ++i) {
        if (i % kWidth == 0) raw.push_back(0);
        const std::size_t colour = static_cast<std::size_t>(frame.pixels[i] & mask) * 3;
        for (std::size_t c = 0; c < 3; ++c) {
            const std::uint32_t over = overlay != nullptr ? overlay[i] : 0;
            const std::uint32_t alpha = over >> 24;
            const std::uint32_t part = over >> (16 - 8 * c) & 0xffu;
            raw.push_back(static_cast<std::uint8_t>((colour_byte(colour + c) * (255 - alpha) + part * alpha) / 255));
        }
    }
    constexpr std::uint8_t kRgb = 2;
    write_png_file(path, kWidth, kHeight, raw, kRgb);
    return std::ifstream(path).good();
}

namespace {

std::filesystem::path reports_dir() {
    const char* xdg = std::getenv("XDG_DATA_HOME");
    if (xdg != nullptr && *xdg != '\0') return std::filesystem::path(xdg) / "laetoli" / "reports";
#ifdef _WIN32
    if (const char* local = std::getenv("LOCALAPPDATA"); local != nullptr && *local != '\0') return std::filesystem::path(local) / "laetoli" / "reports";
#endif
    const char* home = std::getenv("HOME");
    return std::filesystem::path(home != nullptr ? home : ".") / ".local" / "share" / "laetoli" / "reports";
}

std::string time_now() {
    std::array<char, 32> text{};
    const std::time_t now = std::time(nullptr);
    std::tm local{};
#ifdef _WIN32
    if (localtime_s(&local, &now) != 0) return "unknown";
#else
    if (localtime_r(&now, &local) == nullptr) return "unknown";
#endif
    std::strftime(text.data(), text.size(), "%Y%m%d-%H%M%S", &local);
    return text.data();
}

}  // namespace

std::string write_bug_report(const Session& game, const KeyLog& log, const std::string& why, const ReportForm* form) {
    const int level = game.level_index() + 1;
    const std::filesystem::path dir = reports_dir() / (time_now() + "_level" + std::to_string(level));
    std::error_code error;
    std::filesystem::create_directories(dir, error);
    if (error) return {};
    const core::State& s = game.state_for_report();
    std::ofstream report(dir / "report.md", std::ios::binary);
    report << "# Laetoli bug report\n\n" << why << "\n\n";
    if (form != nullptr) {
        report << "- Tag: " << form->tag << "\n- Happens: " << form->happens << "\n";
    }
    report << "- laetoli " << core::version() << " (" << core::build_id() << ")\n";
    report << "- Upscaling's code: " << enhance::kernel_description() << "\n";
    report << "- Level " << level << ", started as " << log.mode << " at level " << log.level + 1 << "\n";
    report << "- Player at x " << s.player_x << ", y " << s.player_y << "; camera at column " << s.camera_col << ", row " << s.camera_row << "\n";
    report << "- To begin there: `laetoli --game-dir DIR --level " << level << " --play level --at " << s.player_x << "," << s.player_y << "`\n";
    report << "- Lives " << int{s.records.b(core::place::kLives)} << ", energy " << int{s.records.b(core::place::kEnergy)} << "\n";
    report << "- Frame count " << s.frame_count << ", timer " << s.timer_ticks << "\n";
    if (s.stopped_at != 0) report << "- Stopped at cs:" << std::hex << s.stopped_at << std::dec << ", not written\n";
    report << "- " << log.events.size() << " keys, in keys.jsonl. `laetoli --game-dir DIR --replay keys.jsonl` plays them again.\n";
    if (form != nullptr && !form->notes.empty()) report << "\n## Notes\n\n```text\n" << form->notes << "\n```\n";  // fenced, so its lines stay lines
    if (!report) return {};
    if (!log.save((dir / "keys.jsonl").string())) return {};
    if (!write_png((dir / "screen.png").string(), game.page(), game.palette())) return {};
    return dir.string();
}

}  // namespace app
