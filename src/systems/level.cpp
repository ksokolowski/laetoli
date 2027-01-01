// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "systems/sparkles.hpp"
#include "systems/level.hpp"

#include <algorithm>
#include <utility>
#include <array>
#include <cstddef>
#include <cstring>
#include <string>

#include "core/places.hpp"
#include "core/state.hpp"
#include "core/timer.hpp"
#include "core/word.hpp"
#include "systems/camera.hpp"
#include "systems/draw_tiles.hpp"
#include "systems/entities.hpp"
#include "systems/level_rules.hpp"
#include "systems/rising_walls.hpp"
#include "systems/draw_frame.hpp"
#include "systems/sprites.hpp"
#include "systems/tile_layout.hpp"

namespace systems {
namespace {

using namespace layout;

constexpr std::size_t kDataSegmentInProgram = 0xa3f0;
constexpr std::size_t kSegmentBytes = 0x10000;
constexpr char kLevelLetters[] = "123456789ABCDEFG";    // cs:3f09
constexpr std::uint16_t kMapPagesTable = 0x2d30;        // cs:431a
constexpr std::size_t kMapPages = 0x2cf5;
constexpr std::uint16_t kBackdropTable = core::place::kBackdropLetters;
constexpr std::uint16_t kPaletteTable = 0x2d00;         // cs:44b5
constexpr std::uint16_t kLevelBlock = 0x7e5e;           // cs:3f3c
constexpr std::size_t kLevelBlockBytes = 0x13a5;
constexpr std::ptrdiff_t kRecording = 0x3f;
constexpr int kRecordingWords = 0x400;
// What a level's load leaves alone: the recording and the keys, the score and its lives, and the title's change to the camera's table.
constexpr std::array<std::pair<std::uint16_t, std::uint16_t>, 17> kCarriedRecords{{{0xa336, 6}, {0xa32e, 2}, {0xa3f7, 0x30}, {0x3f, 0x800}, {core::place::kKeyTable, 0x80}, {0x6c0c, 6}, {0x6c12, 0x71}, {0x6c9e, 2}, {0x6ca7, 2}, {0x78c4, 2}, {0x2de2, 2}, {0x2dee, 2}, {0x6bc2, 2}, {0xa324, 9}, {0xa4f7, 2}, {0xa515, 2}, {0xa519, 2}}};
constexpr std::uint16_t kRecordsToSave = 0x815e;
constexpr std::uint16_t kSavedRecords = 0x9203;
constexpr std::uint16_t kPlatformRecords = 0x9107;
constexpr std::uint16_t kSavedRecordBytes = 0x10a5;
constexpr std::size_t kBackdropPlaneBytes = 8000;
constexpr std::size_t kTileTableBytes = 0x200;
constexpr std::size_t kTileBytes = 128;
constexpr int kTileCount = 256;
constexpr int kPlanes = core::Planar::kPlanes;
constexpr int kTileRowBytes = kTileRows * kRowBytes;
constexpr int kMapRowsDrawn = 12;
constexpr int kMapColsDrawn = 20;
constexpr int kViewHeight = 176;

void copy_tile_to_vram(const formats::Bytes& source, std::size_t from, core::Planar& vram, std::uint16_t to) {
    for (int plane = 0; plane < kPlanes; ++plane) {
        for (std::size_t i = 0; i < kTilePlaneBytes; ++i) {
            vram.at(plane, static_cast<std::uint16_t>(to + i)) = source[from + static_cast<std::size_t>(plane) * kTilePlaneBytes + i];
        }
    }
}

// cs:4316 and cs:4389. A number below 0x100 is a tile in the level's file, the others in the shared file. Returns the bytes the
// file's own tiles take. A number past the end of the shared file is never drawn by the program's levels, as far as read.
std::size_t place_tile_copies(const formats::Bytes& file, const formats::Bytes& shared, std::size_t table, core::Planar& vram) {
    std::size_t own = 0;
    for (int i = 0; i < kTileCount; ++i) {
        const std::uint16_t number = formats::word_at(file, table + static_cast<std::size_t>(i) * 2);
        const auto to = static_cast<std::uint16_t>(kTileCopies + i * kTilePlaneBytes);
        if (number < 0x100) {
            own += kTileBytes;
            const std::size_t from = table + kTileTableBytes + number * kTileBytes;
            if (from + kTileBytes <= file.size()) copy_tile_to_vram(file, from, vram, to);
        } else {
            const std::size_t from = (number - std::size_t{0x100}) * kTileBytes;
            if (from + kTileBytes <= shared.size()) copy_tile_to_vram(shared, from, vram, to);
        }
    }
    return own;
}

// A byte for each of a tile's rows and columns of bytes, with a bit set where the pixel is colour 0.
std::array<std::uint8_t, kTilePlaneBytes> colour_zero_mask(const core::Planar& vram, std::uint16_t from) {
    std::array<std::uint8_t, kTilePlaneBytes> mask{};
    for (std::size_t i = 0; i < mask.size(); ++i) {
        std::uint8_t opaque = 0;
        for (int plane = 0; plane < kPlanes; ++plane) opaque |= vram.at(plane, static_cast<std::uint16_t>(from + i));
        mask[i] = static_cast<std::uint8_t>(~opaque);
    }
    return mask;
}

// cs:4232: a tile with no colour 0 is plain, one all colour 0 only shows what's behind, and each of the rest gets a mask.
void classify_tiles(const core::Planar& vram, std::vector<std::uint8_t>& data) {
    std::uint8_t next_kind = kFirstMaskedKind;
    for (int tile = 0; tile < kTileCount; ++tile) {
        const auto mask = colour_zero_mask(vram, static_cast<std::uint16_t>(kTileCopies + tile * kTilePlaneBytes));
        const bool none = std::all_of(mask.begin(), mask.end(), [](std::uint8_t m) { return m == 0; });
        const bool all = std::all_of(mask.begin(), mask.end(), [](std::uint8_t m) { return m == 0xff; });
        std::uint8_t kind = none ? kKindPlain : kKindBehindOnly;
        if (!none && !all) {
            kind = next_kind++;
            const auto to = static_cast<std::ptrdiff_t>(kTileMasks) + static_cast<std::ptrdiff_t>(kind - kFirstMaskedKind) * kTilePlaneBytes;
            std::copy(mask.begin(), mask.end(), data.begin() + to);
        }
        data[static_cast<std::size_t>(kTileKinds) + static_cast<std::size_t>(tile)] = kind;
    }
}

// cs:2e17: the program stores each sprite's y hot spot from its top, and the game wants it from its bottom.
void fix_sprite_hot_spots(std::vector<std::uint8_t>& data) {
    for (std::size_t at = 0; data[0x7191 + at] != 0; at += 2) {
        data[0x752b + at] = static_cast<std::uint8_t>(data[0x7191 + at] - data[0x752b + at]);
    }
}

// cs:42af: which tiles animate, and the tiles they step through.
void build_animated_tile_tables(std::vector<std::uint8_t>& data) {
    for (std::size_t tile = 0; tile < kTileCount; ++tile) {
        const auto t = static_cast<std::uint8_t>(tile);
        if ((data[0x805e + tile] & 0x80) == 0) {
            data[0x6688 + tile] = t;
            data[0x6788 + tile] = t;
            data[0x6888 + tile] = t;
            data[0x6988 + tile] = 0;
            continue;
        }
        const auto a = t;
        const auto b = static_cast<std::uint8_t>(t + 1);
        const auto c = static_cast<std::uint8_t>(t + 2);
        data[0x6688 + tile] = a;
        data[0x6788 + tile + 2] = a;
        data[0x6888 + tile + 1] = a;
        data[0x6688 + tile + 1] = b;
        data[0x6788 + tile] = b;
        data[0x6888 + tile + 2] = b;
        data[0x6688 + tile + 2] = c;
        data[0x6788 + tile + 1] = c;
        data[0x6888 + tile] = c;
        data[0x6988 + tile] = 1;
        data[0x6988 + tile + 1] = 1;
        data[0x6988 + tile + 2] = 1;
        tile += 2;
    }
}

void place_backdrop(const formats::Bytes& backdrop, core::Planar& vram) {
    for (int plane = 0; plane < kPlanes; ++plane) {
        for (std::size_t i = 0; i < kBackdropPlaneBytes; ++i) {
            vram.at(plane, static_cast<std::uint16_t>(kBackdrop + i)) = backdrop.at(static_cast<std::size_t>(plane) * kBackdropPlaneBytes + i);
        }
    }
}

void update_scroll_start(core::State& s) { s.scroll_base = 0x3f40; }

}  // namespace

// cs:2e73: the file holds each frame's four planes. The program adds a mask to each, as the OR of the four.
void prepare_sprites(const formats::Bytes& file, const core::ProgramData& data, core::Video& video) {
    video.sprites.clear();
    video.sprite_at.clear();
    std::size_t from = 0;
    for (std::uint16_t entry = 0x7190; data.byte(entry) != 0; entry = core::wrap16(entry + 2)) {
        const int width = data.byte(entry);
        const std::size_t plane = static_cast<std::size_t>((width + 7) / 8) * data.byte(core::wrap16(entry + 1));
        video.sprite_at.push_back(video.sprites.size());
        for (std::size_t i = 0; i < plane; ++i) {
            std::uint8_t mask = 0;
            for (std::size_t p = 0; p < 4; ++p) mask |= file.at(from + p * plane + i);
            video.sprites.push_back(mask);
        }
        video.sprites.insert(video.sprites.end(), file.begin() + static_cast<std::ptrdiff_t>(from), file.begin() + static_cast<std::ptrdiff_t>(from + 4 * plane));
        from += 4 * plane;
    }
}

Level Level::load(const core::GameFiles& files, int index, core::Video& video) {
    core::Planar& vram = video.vram;
    const formats::Bytes& program = files.unpacked("PRE2");
    Level level;
    level.data_.assign(kSegmentBytes, 0);
    std::copy(program.begin() + kDataSegmentInProgram, program.end(), level.data_.begin());
    fix_sprite_hot_spots(level.data_);
    const core::ProgramData tables(level.data_.data());
    const auto i = static_cast<std::uint16_t>(index);

    const formats::Bytes& file = files.unpacked(std::string("LEVEL") + kLevelLetters[index]);
    level.map_.assign(kSegmentBytes, 0);
    // Past the map, the original holds stale memory from earlier loads, which only pickups falling off the level read. Here it's empty.
    const std::size_t map_size = std::size_t{tables.byte(static_cast<std::uint16_t>(kMapPagesTable + i))} * 256;
    std::copy(file.begin(), file.begin() + static_cast<std::ptrdiff_t>(std::min(file.size(), map_size)), level.map_.begin());
    const std::uint8_t map_pages = tables.byte(static_cast<std::uint16_t>(kMapPagesTable + i));
    level.data_[kMapPages] = map_pages;  // cs:431e
    level.data_[core::place::kLevelNumber] = static_cast<std::uint8_t>(index);
    level.index_ = index;
    level.map_bytes_ = std::size_t{map_pages} * 256;
    const std::size_t own_tiles = place_tile_copies(file, files.unpacked("UNION"), level.map_bytes_, vram);

    const std::size_t block = level.map_bytes_ + kTileTableBytes + own_tiles;
    const std::size_t block_end = std::min(block + kLevelBlockBytes, file.size());
    if (block < block_end) std::copy(file.begin() + static_cast<std::ptrdiff_t>(block), file.begin() + static_cast<std::ptrdiff_t>(block_end), level.data_.begin() + kLevelBlock);

    const formats::Bytes& recording = files.unpacked("KEYB");  // cs:0120 copies it at start-up
    std::copy(recording.begin(), recording.end(), level.data_.begin() + kRecording);

    classify_tiles(vram, level.data_);
    build_animated_tile_tables(level.data_);
    place_backdrop(files.unpacked(std::string("BACK") + static_cast<char>(tables.byte(static_cast<std::uint16_t>(kBackdropTable + i)))), vram);

    const std::uint16_t palette = tables.word(static_cast<std::uint16_t>(kPaletteTable + i * 2));
    level.palette_.assign(level.data_.begin() + palette, level.data_.begin() + palette + 48);
    prepare_sprites(files.unpacked("SPRITES"), level.data(), video);
    video.fonts = files.unpacked("ALLFONTS");
    video.front_tiles = files.unpacked("FRONT");
    video.front_tiles.resize(0x10000);
    return level;
}

std::uint8_t Level::map_at(std::uint16_t row, std::uint16_t col) const {
    const std::size_t at = static_cast<std::size_t>(row) * std::size_t{256} + col;
    return at < map_.size() ? map_[at] : 0;
}

// cs:414d: frames are stored relative to where the level's sprites start.
void rebase_frames(core::State& s, const core::ProgramData& data) {
    core::Records& r = s.records;
    const std::uint16_t base = data.word(0x8c89);
    for (int i = 0; i < 0x46; ++i) {
        const auto at = static_cast<std::uint16_t>(0x8f1d + i * 7 + 4);
        if (r.w(at) != 0xffff) r.set_w(at, core::wrap16(r.w(at) - base + 0x35));
    }
    for (std::size_t i = 0; i < s.platforms.size(); ++i) {
        auto& p = s.platforms[i];
        for (std::size_t b = 0; b < p.bytes.size(); ++b) p.bytes[b] = data.byte(static_cast<std::uint16_t>(0x9107 + i * 0xf + b));
        if (p.word(4) != 0xffff) p.set_word(4, core::wrap16(p.word(4) - base + 0x35));
    }
}

// cs:4182: and so are the spawn records'.
void rebase_spawn_records(core::State& s, const core::ProgramData& data) {
    core::Records& r = s.records;
    const std::uint16_t low = data.word(0x8c89);
    const std::uint16_t high = data.word(0x8c8b);
    if (low != 0xffff) {
        for (std::uint16_t at = 0x8489; r.b(at) <= 0x32; at = core::wrap16(at + core::signed_byte(r.b(at)))) {
            const std::uint16_t frame = r.w(core::wrap16(at + 2));
            if (frame == 0xffff) continue;
            if (frame >= high) {
                r.set_w(core::wrap16(at + 2), core::wrap16(frame - high + 0x138));
            } else if (frame >= low) {
                r.set_w(core::wrap16(at + 2), core::wrap16(frame - low + 0x35));
            }
        }
    }
    r.set_w(0x8c89, 0x35);
    r.set_w(0x8c8b, 0x138);
}

// cs:3ead: breakable tiles swap in over what they hide.
void place_breakables(core::State& s, core::MapView map) {
    core::Records& r = s.records;
    std::uint16_t count = 0;
    for (int i = 0; i < 0x50; ++i) {
        const auto at = static_cast<std::uint16_t>(0x8c8d + i * 5);
        const std::uint16_t cell = r.w(core::wrap16(at + 3));
        if (cell == 0xffff) continue;
        ++count;
        const std::uint8_t shown = r.b(at);
        r.set_b(core::wrap16(at + 1), map.at(cell));
        map.set(cell, shown);
    }
    r.set_w(core::place::kBlocksPlaced, core::wrap16(r.w(core::place::kBlocksPlaced) + count));
}

// cs:40bd: the bonus letters, in order of x, take their tiles from the machine's code, four to a word.
std::uint16_t level_code(MachineCode machine, int index) {
    const auto mixed = static_cast<std::uint16_t>(static_cast<std::uint16_t>(index ^ 0x55a3) * machine.hash);
    const int turn = machine.rotation & 0xf;
    return static_cast<std::uint16_t>(turn == 0 ? mixed : (mixed << turn) | (mixed >> (16 - turn)));
}

void place_bonus_letters(core::State& s, const core::ProgramData& data, MachineCode machine) {
    core::Records& r = s.records;
    std::vector<std::uint16_t> letters;
    for (int i = 0; i < 0x46; ++i) {
        const auto at = static_cast<std::uint16_t>(0x8f1d + i * 7);
        const auto kind = static_cast<std::uint16_t>((r.w(core::wrap16(at + 4)) & 0x1fff) - 0x11b);
        if (kind <= 0xf) letters.push_back(at);
    }
    if (letters.empty() || (letters.size() & 3) != 0) return;
    std::stable_sort(letters.begin(), letters.end(), [&](std::uint16_t a, std::uint16_t b) { return r.w(a) < r.w(b); });
    const int level_index = core::signed_byte(static_cast<std::uint8_t>(data.byte(core::place::kLevelNumber) + (data.byte(core::place::kDifficulty) != 0 ? 0xa : 0)));
    const auto mixed = static_cast<std::uint16_t>(static_cast<std::uint16_t>(level_index ^ 0x55a3) * machine.hash);
    const int turn = machine.rotation & 0xf;
    const auto code = static_cast<std::uint16_t>(turn == 0 ? mixed : (mixed << turn) | (mixed >> (16 - turn)));
    for (std::size_t i = 0; i < letters.size(); ++i) {
        const int nibble = (code >> (12 - 4 * (i & 3))) & 0xf;
        r.set_w(core::wrap16(letters[i] + 4), static_cast<std::uint16_t>(nibble + 0x11b));
    }
}

// cs:55fc: nothing moving yet.
void clear_entities(core::State& s) {
    core::Records& r = s.records;
    for (std::uint16_t at = 0x4f1c; at < 0x5732; ++at) r.set_b(at, 0);
    for (int i = 0; i < 0x74; ++i) {
        const auto at = static_cast<std::uint16_t>(0x4f0a + i * 0x12);
        r.set_w(core::wrap16(at + 4), 0xffff);
        r.set_b(core::wrap16(at + 0x11), 0);
    }
    s.move_input_copy = 0;  // the first slot's timer, in a byte of its own here
    s.weapon_frame = 0xffff;
    s.sprite_frame = 0xffff;
    for (auto& marker : s.trail) marker = {0, 0, 0xffff};
}

// cs:5237: everything that only lasts a life.
void clear_frame_fields(core::State& s) {
    for (std::uint16_t at = 0x6bc4; at < 0x6c0c; ++at) s.records.set_b(at, 0);
    s.fine_y = s.has_glider = s.gliding = s.glider_run = s.attack_lock = s.weapon_charge = s.sprite_flags = s.attacking = 0;
    s.rise_step = s.falling_frames = s.running_for = s.camera_held = s.any_move_input = s.any_climb_input = s.jump_wait = 0;
    s.warp_ready = s.dying = s.demo_over = s.unused_timer = s.shake_left = s.camera_catching_x = s.camera_catching_y = 0;
    s.landed = s.on_platform = s.letters_flash = 0;
    s.fall_start_y = s.frame_count = s.invincible_left = s.idle_ticks = s.camera_target_row = s.wind = s.shake = s.platform_dx = s.platform_dy = 0;
    s.speed_x = s.facing_word = s.anim_position = s.speed_y = 0;
    s.speed_x_shift = s.move_anim = s.ground_anim = s.move_override = 0;
    s.trail_next = 0;
}

// cs:3af2: the camera back at the map's corner.
void home_camera(core::State& s) {
    s.camera_col = s.camera_row = s.camera_wrap_col = s.camera_wrap_row = 0;
    s.scroll_base = 0x3f40;
}

// cs:407b: how much food the level holds, for the end-of-level tally.
void count_food(core::Records& r, const core::ProgramData& data) {
    std::uint16_t food = 0;
    for (int i = 0; i < 0x46; ++i) {
        const std::uint16_t kind = r.w(static_cast<std::uint16_t>(0x8f1d + i * 7 + 4));
        if (kind == 0xffff || kind < 0x6e || kind > 0xdb) continue;
        if (kind >= 0x80 || kind <= 0x75) ++food;
    }
    r.set_w(core::place::kFoodPlaced, core::wrap16(r.w(core::place::kFoodPlaced) + food));
    const std::uint8_t level = data.byte(core::place::kLevelNumber);
    if (rules_of(data).tally_may_double && data.byte(static_cast<std::uint16_t>(0x2cf6 + level)) != 0xff) {
        r.set_w(core::place::kFoodPlaced, core::wrap16(r.w(core::place::kFoodPlaced) * 2));
        r.set_w(core::place::kBlocksPlaced, core::wrap16(r.w(core::place::kBlocksPlaced) * 2));
    }
}

// cs:5237: the rest of the level's records, ready to run.
void reset_records(core::Records& r, const core::ProgramData& data, int level_index) {
    for (std::uint16_t at = 0x6ea9; at < 0x6f49; at = static_cast<std::uint16_t>(at + 2)) r.set_w(at, 0x55aa);
    for (std::uint16_t at = 0x7de6; at < 0x7e5e; ++at) r.set_b(at, 0xff);
    for (std::uint16_t at = 0x7daf; at < 0x7de6; ++at) r.set_b(at, 0xff);
    r.set_b(core::place::kEnergy, 3);
    r.set_w(0xa517, 0xffff);
    r.set_w(0x2dbc, data.word(core::wrap16(0x2d40 + level_index * 2)));
    r.set_w(0x2dbe, 0);
    for (int i = 0; i < 0x100; ++i) {
        scatter_random(r);  // cs:527a draws two and keeps the second in both bytes
        const std::uint8_t kept = scatter_random(r);
        r.set_w(static_cast<std::uint16_t>(0x6ca9 + i * 2), static_cast<std::uint16_t>(kept << 8 | kept));
    }
}

// cs:01f6: where the scatter's numbers start, after cs:5237's have been drawn.
void seed_scatter(core::Records& r) {
    r.set_b(0x2cec, 5);
    r.set_b(0x2ced, 0x22);
    r.set_b(0x2cee, 0x86);
    r.set_w(0x2cef, 0xe58d);
}

// cs:3b35: the camera finds the player, and the first of the view's copied.
void settle_camera(core::State& s, const core::ProgramData& data, core::MapView map) {
    do {
        follow_player(s, data, map, true);
    } while (s.camera_catching_y != 0 || s.camera_catching_x != 0);
    if ((s.camera_lock_flags & 2) == 0 && static_cast<std::uint16_t>(core::sar4(s.player_x) - s.camera_col) >= 0xc) {
        for (int i = 0; i < 0xa; ++i) scroll_right(s, data, map);
    }
    s.redraw_all = 1;
    s.redraw_marker = 0x55aa;
    redraw_view(s, data, map);
}

// cs:8efd: a game that's played is recorded over the demo.
void clear_recording(core::Records& r) {
    for (int word = 0; word < kRecordingWords; ++word) r.set_w(static_cast<std::uint16_t>(kRecording + std::ptrdiff_t{word} * 2), 0x55aa);
    r.set_b(0x83e, r.b(core::place::kLevelNumber));
    r.set_b(0x83d, r.b(core::place::kDifficulty));
}

void apply_title(core::State& s, const FromTitle& title, std::uint8_t rotation) {
    s.records.set_b(0x27e4, 0xff);  // cs:0d6b's mark for no joystick, which the engine doesn't read
    s.records.set_b(core::place::kLives, title.lives);
    s.weapon_reach = title.weapon_reach;
    s.clock_low = title.clock_low;
    s.clock_high = title.clock_high;
    s.timer_ticks = title.timer_ticks;
    s.timer_phase = title.timer_phase;
    s.records.set_w(0x27ee, title.timer_ticks);
    s.demo_mode = title.demo ? 1 : 0;
    s.demo_position = title.demo_position;
    s.demo_bits = title.demo_bits;
    s.demo_hold = title.demo_hold;
    if (title.demo) return;
    clear_recording(s.records);
    if (rotation >= 3) s.records.set_w(0x78c4, 0x78c6);  // cs:8f1b, and only on the way to a played game
}

void clear_tally_counts(core::Records& r) {
    for (std::uint16_t at = 0x6c12; at < 0x6c83; ++at) r.set_b(at, 0);
    r.set_w(0x6c9e, 0);
}

void restart_level(core::State& s, const core::ProgramData& data, core::MapView map) {
    core::Records& r = s.records;
    const std::uint16_t x = r.w(0x6bad);
    const std::uint16_t y = r.w(0x6baf);
    clear_frame_fields(s);
    for (std::uint16_t i = 0; i < kSavedRecordBytes; ++i) r.set_b(static_cast<std::uint16_t>(kRecordsToSave + i), r.b(static_cast<std::uint16_t>(kSavedRecords + i)));
    for (std::size_t i = 0; i < s.platforms.size(); ++i) {
        for (std::size_t b = 0; b < s.platforms[i].bytes.size(); ++b) s.platforms[i].bytes[b] = r.b(static_cast<std::uint16_t>(kPlatformRecords + i * 0xf + b));
    }
    s.camera_lock_flags = r.b(0x8166);
    s.redraw_marker = 0x55aa;
    clear_entities(s);
    restore_rising_walls(s, map);
    s.palette_now.clear();  // cs:5237: the level's own colours again
    reset_records(r, data, data.byte(core::place::kLevelNumber));
    s.player_x = x;
    s.player_y = y;
    home_camera(s);
    if (s.video != nullptr) draw_first_view(s, data, *s.video, map);
    settle_camera(s, data, map);
    if (s.video != nullptr) copy_view_to_page(s, *s.video);
}

core::State start_of_level(Level& level, MachineCode machine, FromTitle title, core::Video* video) {
    level.set_variant(title.variant);
    const core::ProgramData data = level.data();
    core::State s{};
    std::copy_n(&level.data_for_start(), kSegmentBytes, s.records.data());
    core::Records& r = s.records;
    rebase_frames(s, data);
    rebase_spawn_records(s, data);
    r.set_w(core::place::kBlocksPlaced, title.blocks_placed);
    r.set_w(core::place::kBlocksGone, title.blocks_gone);
    r.set_w(core::place::kFoodPlaced, title.food_placed);
    r.set_w(core::place::kFoodTaken, title.food_taken);
    place_breakables(s, level.map());
    place_bonus_letters(s, data, machine);
    for (std::size_t i = 0; i < s.platforms.size(); ++i) {  // the state holds them, but the save takes them as the original's does
        for (std::size_t b = 0; b < s.platforms[i].bytes.size(); ++b) r.set_b(static_cast<std::uint16_t>(kPlatformRecords + i * 0xf + b), s.platforms[i].bytes[b]);
    }
    for (std::uint16_t i = 0; i < kSavedRecordBytes; ++i) r.set_b(static_cast<std::uint16_t>(kSavedRecords + i), r.b(static_cast<std::uint16_t>(kRecordsToSave + i)));  // cs:4065
    save_rising_walls(s, level.map());
    count_food(r, data);
    clear_entities(s);
    reset_records(r, data, level.index());
    seed_scatter(r);
    s.rng.value = data.word(0x28c1);
    s.player_x = data.word(0x8160);
    s.player_y = data.word(0x8162);
    r.set_w(0x6bad, s.player_x);  // cs:4050: the first checkpoint
    r.set_w(0x6baf, s.player_y);
    s.camera_lock_flags = data.byte(0x8166);
    for (std::uint16_t tile = 0; tile < 0x100; ++tile) s.tiles_animate |= data.byte(static_cast<std::uint16_t>(0x6988 + tile));  // cs:430c: any that animate
    s.bumped_tile = data.word(0x6bab);
    s.front_page = title.front_page;
    s.back_page = title.front_page ^ 0x2000;
    s.overlap_for_weapon = data.byte(0xa312);
    update_scroll_start(s);
    s.video = video;
    if (video != nullptr) draw_first_view(s, data, *video, level.map());
    settle_camera(s, data, level.map());
    if (video != nullptr) {
        copy_view_to_page(s, *video);
        copy_view_to_front(s, *video);  // cs:3054, the end of cs:3af2
        draw_status_panel(s, *video);   // cs:454e
        copy_view_to_page(s, *video);   // cs:3a27 again, all its columns, and that's the page first shown
    }
    r.set_w(0x6ca2, 0xffff);  // cs:454e: the status bar's all to draw
    r.set_b(0x6ca4, 0xff);
    r.set_b(0x6ca5, 0xff);
    r.set_b(0x6ca6, 0xff);
    flip_pages(s);  // cs:44fb
    apply_title(s, title, machine.rotation);
    return s;
}

core::State next_level_state(Level& next, const core::State& previous, MachineCode machine, core::Video* video, int ticks) {
    FromTitle title;
    title.variant = previous.records.b(core::place::kDifficulty);
    title.lives = previous.records.b(core::place::kLives);
    title.weapon_reach = previous.weapon_reach;
    title.clock_low = previous.clock_low;
    title.clock_high = previous.clock_high;
    title.timer_ticks = previous.timer_ticks;
    title.timer_phase = previous.timer_phase;
    title.demo_position = previous.demo_position;
    title.demo_bits = previous.demo_bits;
    title.demo_hold = previous.demo_hold;
    title.demo = true;  // the title's clearing of the recording happens once, and not here
    const LevelRules rules = rules_of_level(next.index());
    if (!rules.has_map_before) title.front_page = previous.front_page;
    if (rules.keeps_counts) {
        title.blocks_placed = previous.records.w(core::place::kBlocksPlaced) >> 1;
        title.blocks_gone = previous.records.w(core::place::kBlocksGone);
        title.food_placed = previous.records.w(core::place::kFoodPlaced) >> 1;
        title.food_taken = previous.records.w(core::place::kFoodTaken);
    }
    core::State s = start_of_level(next, machine, title, video);
    // cs:01c4's fill goes by es, and cs:55fc clears all but these. cs:52fe leaves es on the data, then front tiles, sparkles or wind take it away, as does a map or a tally.
    const bool after_tally = previous.records.b(core::place::kLevelExit) == 1 && rules_of_level(next.index() - 1).ends_with_tally;
    const bool fill_lands = !rules.has_map_before && !after_tally && (previous.view_tile_flags & 0x40) == 0 && !any_sparkle(previous) && previous.wind == 0;
    s.weapon_x = fill_lands ? 0xffff : previous.weapon_x;
    s.weapon_y = fill_lands ? 0xffff : previous.weapon_y;
    s.demo_mode = previous.demo_mode;
    s.weapon = previous.weapon;
    s.any_key = 0;  // cs:020f
    core::Records& r = s.records;
    for (const auto& [at, bytes] : kCarriedRecords) std::copy_n(previous.records.data() + at, bytes, r.data() + at);
    r.set_b(0x83e, previous.records.b(0x83e));
    core::advance_timer(s, ticks);
    r.set_w(0x27ee, s.timer_ticks);
    return s;
}

namespace {

// A plane's byte as its eight pixels in memory order, a byte each and the top bit first, each 0 or 1: so a plane's eight shifted by its
// number and or-ed with the others' are the eight colours.
std::array<std::uint64_t, 256> spread_table() {
    std::array<std::uint64_t, 256> table{};
    for (std::size_t b = 0; b < table.size(); ++b) {
        std::array<std::uint8_t, 8> pixels{};
        for (std::size_t i = 0; i < pixels.size(); ++i) pixels[i] = static_cast<std::uint8_t>(b >> (7 - i) & 1);
        std::memcpy(&table[b], pixels.data(), pixels.size());
    }
    return table;
}

}  // namespace

// A byte of each plane at a time, eight pixels at once; a pan shifts the row by whole pixels, so it reads one byte more and skips its first.
core::IndexedFrame frame_from(const core::Planar& vram, std::uint16_t start, int rows, int pan) {
    static const std::array<std::uint64_t, 256> kSpread = spread_table();
    constexpr int kWidth = core::IndexedFrame::kWidth;
    constexpr int kBytes = kWidth / 8 + 1;
    core::IndexedFrame frame;
    std::array<std::uint8_t, static_cast<std::size_t>(kBytes) * 8> row{};
    for (int y = 0; y < rows; ++y) {
        for (int b = 0; b < kBytes; ++b) {
            const auto at = static_cast<std::uint16_t>(start + y * kRowBytes + pan / 8 + b);
            std::uint64_t eight = 0;
            for (int plane = 0; plane < kPlanes; ++plane) eight |= kSpread[vram.at(plane, at)] << plane;
            std::memcpy(row.data() + static_cast<std::size_t>(b) * 8, &eight, sizeof(eight));
        }
        std::memcpy(frame.pixels.data() + static_cast<std::size_t>(y) * kWidth, row.data() + pan % 8, kWidth);
    }
    return frame;
}

core::IndexedFrame draw_map(const Level& level, Camera camera, core::Planar& vram) {
    core::State s{};
    s.fine_y = camera.fine_y;
    const core::ProgramData data = level.data();
    for (int row = 0; row < kMapRowsDrawn; ++row) {
        for (int col = 0; col < kMapColsDrawn; ++col) {
            const int place = row * kTileRowBytes + col * 2;
            s.redraw_from = static_cast<std::uint16_t>(kBackdrop + place);  // cs:348d
            const std::uint8_t tile = level.map_at(static_cast<std::uint16_t>(camera.row + row), static_cast<std::uint16_t>(camera.col + col));
            draw_map_tile(s, data, vram, tile, static_cast<std::uint16_t>(kDrawTarget + place));
        }
    }
    return frame_from(vram, static_cast<std::uint16_t>(kDrawTarget + camera.fine_y * kRowBytes), kViewHeight);
}

}  // namespace systems
