// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "systems/end_screens.hpp"

#include <algorithm>
#include <array>

#include "core/places.hpp"
#include "core/timer.hpp"
#include "core/word.hpp"
#include "systems/colour_fades.hpp"
#include "systems/demo.hpp"
#include "systems/draw_tiles.hpp"
#include "systems/entities.hpp"
#include "systems/level.hpp"
#include "systems/sprites.hpp"
#include "systems/text_page.hpp"

namespace systems {
namespace {

// A plane's bits go into each pixel's bit of that plane's number, from pixel `at`.
void add_plane_at(std::vector<std::uint8_t>& pixels, std::size_t at, const std::uint8_t* plane, std::size_t bytes, unsigned number) {
    for (std::size_t i = 0; i < bytes * 8; ++i) {
        if ((plane[i / 8] >> (7 - i % 8) & 1) != 0) pixels[at + i] |= static_cast<std::uint8_t>(1U << number);
    }
}
void add_plane(std::vector<std::uint8_t>& pixels, const std::uint8_t* plane, std::size_t bytes, unsigned number) { add_plane_at(pixels, 0, plane, bytes, number); }

}  // namespace

namespace {

using core::as_signed;
using core::Records;
using core::State;
using core::wrap16;
using namespace entity;

constexpr double kRetraceSeconds = 1.0 / 70.086;
constexpr std::size_t kPaletteBytes = 0x300;
constexpr std::size_t kPictureBytes = 64000;
constexpr std::uint16_t kF4Key = 0x2832;

// cs:0bbe's test: fire or F4.
bool wait_key_held(const State& s) { return s.input_fire != 0 || s.records.b(kF4Key) != 0; }

// GAMEOVER's scene.
constexpr std::uint16_t kWeaponFrame = 0x4f0a, kFirstLetter = 0x4f1c, kLetters = 0xb018, kSlotBytes = 0x12;
constexpr std::uint16_t kFirstMarker = 0x4f76;  // the last three letters' slots are the trail's, which the state holds
constexpr int kAllSlots = 0x74, kLetterCount = 8;
constexpr std::uint16_t kFirstPiece = 0x5060, kPieceX = 0x96, kWaving = 0x5088;
constexpr std::uint16_t kCircling = 0x5138, kCirclingFirstCopy = 0x4fd0, kCirclingBaseY = 0x135;
constexpr int kCirclingCount = 3;
constexpr std::uint16_t kBackCopy = 0x3f40;
constexpr std::uint16_t kGameOverColours = 0xafe8;
constexpr std::size_t kPageBytes = 8000;
constexpr int kBandBytes = 0x1b80, kRowBytes = 0x28;
constexpr std::uint8_t kPictureRisesTo = 0xb9;
constexpr std::uint16_t kGameOverClock = 0x276;

// The player's slot lies in the state, and the others in the records.
void set_slot(State& s, std::uint16_t slot, std::uint16_t x, std::uint16_t y, std::uint16_t frame) {
    if (slot == kFirstLetter) {
        s.player_x = x;
        s.player_y = y;
        s.sprite_frame = frame;
        return;
    }
    if (slot >= kFirstMarker && slot < kFirstMarker + static_cast<int>(s.trail.size()) * kSlotBytes) {
        s.trail[static_cast<std::size_t>((slot - kFirstMarker) / kSlotBytes)] = {x, y, frame};
        return;
    }
    s.records.set_w(slot, x);
    s.records.set_w(wrap16(slot + kY), y);
    s.records.set_w(wrap16(slot + kFrame), frame);
}

void set_bob(State& s, std::uint16_t slot, std::uint16_t speed) {
    if (slot == kFirstLetter) {
        s.speed_y = speed;
    } else {
        s.records.set_w(wrap16(slot + 0xe), speed);
    }
}

void place_letters(State& s, const core::ProgramData& data) {
    std::uint16_t x = 0x2c;
    for (int i = 0; i < kLetterCount; ++i) {
        const auto slot = static_cast<std::uint16_t>(kFirstLetter + i * kSlotBytes);
        set_slot(s, slot, x, 0xe0, static_cast<std::uint16_t>(data.byte(static_cast<std::uint16_t>(kLetters + i)) + 0xb0));
        auto bob = static_cast<std::uint16_t>(scatter_random(s.records) & 7);
        if (i < 4 && bob == 0) bob = 1;  // cs:9bc0: only the first word's never starts still
        set_bob(s, slot, bob);
        x = wrap16(x + 0x18);
        if (i == 3) x = wrap16(x + 0x30);
    }
}

void place_pieces(State& s) {
    constexpr std::array<std::array<std::uint16_t, 3>, 4> kPieces{{{kPieceX, 0x135, 0x64}, {kPieceX + 1, 0x108, 0x1c4}, {kPieceX, 0x121, 0x68}, {kPieceX, 0x119, 0x62}}};
    for (std::size_t i = 0; i < kPieces.size(); ++i) set_slot(s, static_cast<std::uint16_t>(kFirstPiece + i * kSlotBytes), kPieces[i][0], kPieces[i][1], kPieces[i][2]);
    constexpr std::array<std::array<std::uint16_t, 2>, 3> kCircles{{{0, 0xb020}, {0x55, 0xb032}, {0xaa, 0xb054}}};
    for (std::size_t i = 0; i < kCircles.size(); ++i) {
        const auto slot = static_cast<std::uint16_t>(kCircling + i * kSlotBytes);
        s.records.set_b(wrap16(slot + 8), static_cast<std::uint8_t>(kCircles[i][0]));
        s.records.set_w(wrap16(slot + kAnim), kCircles[i][1]);
    }
}

std::uint16_t slot_bob(const State& s, std::uint16_t slot) { return slot == kFirstLetter ? s.speed_y : s.records.w(wrap16(slot + 0xe)); }

// cs:9cf0
void bob_letters(State& s) {
    for (int i = 0; i < kLetterCount; ++i) {
        const auto slot = static_cast<std::uint16_t>(kFirstLetter + i * kSlotBytes);
        std::uint16_t bob = wrap16(slot_bob(s, slot) + 1);
        if (core::signed_byte(static_cast<std::uint8_t>(bob)) >= 8) bob = wrap16(-bob + 1);
        set_bob(s, slot, bob);
        if (slot == kFirstLetter) {
            s.player_y = wrap16(s.player_y + bob);
        } else if (slot >= kFirstMarker) {
            auto& marker = s.trail[static_cast<std::size_t>((slot - kFirstMarker) / kSlotBytes)];
            marker.y = wrap16(marker.y + bob);
        } else {
            s.records.set_w(wrap16(slot + kY), wrap16(s.records.w(wrap16(slot + kY)) + bob));
        }
    }
}

int scaled_by_sine(const core::ProgramData& data, std::uint16_t table, std::uint8_t angle, int scale) {
    return static_cast<std::int16_t>(core::signed_byte(data.byte(wrap16(table + angle))) * scale >> 6);
}

// cs:9d0c
void circle(State& s, const core::ProgramData& data, std::uint16_t slot, int i) {
    Records& r = s.records;
    r.set_w(static_cast<std::uint16_t>(kCirclingFirstCopy + i * kSlotBytes + kFrame), kNone);
    const std::uint8_t angle = r.b(wrap16(slot + 8));
    r.set_w(slot, wrap16(scaled_by_sine(data, 0x6f90, angle, 0x41) + 0x96));
    const int across = scaled_by_sine(data, 0x7090, angle, 0xa);
    r.set_w(wrap16(slot + 6), wrap16(across));
    r.set_w(wrap16(slot + kY), wrap16(across + kCirclingBaseY));
    r.set_b(wrap16(slot + 8), static_cast<std::uint8_t>(angle + 2));
    std::uint16_t at = r.w(wrap16(slot + kAnim));
    while (as_signed(data.word(at)) < 0) at = wrap16(at + data.word(at));
    const auto frame = static_cast<std::uint16_t>(wrap16(data.word(at) + 0x138) | (r.w(wrap16(slot + 6)) & 0x8000));
    r.set_w(wrap16(slot + kFrame), frame);
    r.set_w(wrap16(slot + kAnim), wrap16(at + 2));
}

void swap_slots(Records& r, std::uint16_t a, std::uint16_t b) {
    for (std::uint16_t i = 0; i < kSlotBytes; ++i) {
        const std::uint8_t kept = r.b(wrap16(a + i));
        r.set_b(wrap16(a + i), r.b(wrap16(b + i)));
        r.set_b(wrap16(b + i), kept);
    }
}

// cs:9d98: the lowest first, and those in front of the picture's piece go in slots drawn before it.
void order_circling(Records& r) {
    for (int i = 0; i < kCirclingCount - 1;) {
        const auto slot = static_cast<std::uint16_t>(kCircling + i * kSlotBytes);
        const auto next = wrap16(slot + kSlotBytes);
        if (as_signed(r.w(wrap16(next + kY))) >= as_signed(r.w(wrap16(slot + kY)))) {
            swap_slots(r, slot, next);
            i = 0;
        } else {
            ++i;
        }
    }
    for (int i = 0; i < kCirclingCount - 1; ++i) {
        const auto slot = static_cast<std::uint16_t>(kCircling + i * kSlotBytes);
        if (as_signed(r.w(wrap16(slot + kY))) < kCirclingBaseY) continue;
        for (std::uint16_t b = 0; b < kSlotBytes; ++b) r.set_b(static_cast<std::uint16_t>(kCirclingFirstCopy + i * kSlotBytes + b), r.b(wrap16(slot + b)));
        r.set_w(wrap16(slot + kFrame), kNone);
    }
}

// cs:9cc0
void game_over_step(State& s, const core::ProgramData& data) {
    if (s.fine_y < kPictureRisesTo) ++s.fine_y;
    Records& r = s.records;
    if ((s.frame_count & 3) == 0) {
        auto wave = static_cast<std::uint16_t>((r.w(kWaving) & 0x1fff) + 1);
        if (wave >= 0x6e) wave = 0x68;
        r.set_w(kWaving, wave);
    }
    bob_letters(s);
    for (int i = 0; i < kCirclingCount; ++i) circle(s, data, static_cast<std::uint16_t>(kCircling + i * kSlotBytes), i);
    order_circling(r);
}

}  // namespace

PictureScreen::PictureScreen(const std::vector<std::uint8_t>& file, int colours, State& s)
    : s_(s), picture_(file.begin() + kPaletteBytes, file.begin() + kPaletteBytes + kPictureBytes) {
    std::vector<std::uint8_t> dac(kPaletteBytes, 0);
    fading_in_.push_back({dac});
    fade_in_colours(dac, colours, file.data(), [&] { fading_in_.push_back({dac}); });
    shown_ = dac;
    fade_out_colours(dac, colours, [&] { fading_out_.push_back({dac}); });
}

// As long as the fades show, then until a key's down and up, then the fade out. Reading through cs:0dc1 is what keeps the recorder going.
bool PictureScreen::step() {
    seconds_ = kRetraceSeconds;
    if (next_ < fading_in_.size()) {
        shown_ = fading_in_[next_++].dac;
        return true;
    }
    if (next_ == fading_in_.size()) {
        seconds_ = core::ticks_to_seconds(1);
        read_input(s_);
        core::advance_timer(s_, 1);
        const bool held = wait_key_held(s_);
        key_down_ = key_down_ || held;
        if (held || !key_down_) return true;
        ++next_;
    }
    const std::size_t out = next_ - fading_in_.size() - 1;
    if (out >= fading_out_.size()) return false;
    shown_ = fading_out_[out].dac;
    ++next_;
    return true;
}

core::IndexedFrame PictureScreen::page() const {
    core::IndexedFrame frame;
    std::copy(picture_.begin(), picture_.end(), frame.pixels.begin());
    return frame;
}


BigPicture end_picture(const core::GameFiles& files) {
    constexpr std::size_t kPlaneBytes = 0x81b0;
    constexpr std::size_t kColourBytes = 48;
    BigPicture big;
    big.pixels.assign(static_cast<std::size_t>(BigPicture::kWidth) * BigPicture::kHeight, 0);
    const auto& lower = files.unpacked("LEVELH");
    const auto& upper = files.unpacked("LEVELI");
    add_plane(big.pixels, lower.data(), kPlaneBytes, 0);
    add_plane(big.pixels, lower.data() + kPlaneBytes, kPlaneBytes, 1);
    add_plane(big.pixels, upper.data(), kPlaneBytes, 2);
    add_plane(big.pixels, upper.data() + kPlaneBytes, kPlaneBytes, 3);
    big.palette.resize(kColourBytes);
    for (std::size_t i = 0; i < kColourBytes; ++i) big.palette[i] = static_cast<std::uint8_t>(i / 3 * 4);  // cs:2642
    return big;
}

bool end_picture_keys_held(const State& s) {
    constexpr std::uint8_t kCtrl = 0x1d, kAlt = 0x38, kE = 0x12;
    const auto held = [&s](std::uint8_t key) { return s.records.b(static_cast<std::uint16_t>(core::place::kKeyTable + key)) != 0; };
    if (!held(kCtrl) || !held(kAlt) || !held(kE)) return false;
    for (std::uint8_t key = 1; key < 0x7f; ++key) {
        if (key != kCtrl && key != kAlt && key != kE && held(key)) return false;
    }
    return true;
}

GameOverScreen::GameOverScreen(State& s, const core::ProgramData& data, const core::GameFiles& files, core::Video& video)
    : s_(s), data_(data), video_(video), palette_(48) {
    s.camera_col = s.camera_row = 0;
    s.shake = 0;
    s.fine_y = 0;
    const auto& file = files.unpacked("GAMEOVER");
    for (int plane = 0; plane < core::Planar::kPlanes; ++plane) {
        for (std::size_t i = 0; i < kPageBytes; ++i) {
            video.vram.at(plane, static_cast<std::uint16_t>(kBackCopy + i)) = 0;
            video.vram.at(plane, static_cast<std::uint16_t>(kBackCopy + kPageBytes + i)) = file[static_cast<std::size_t>(plane) * kPageBytes + i];
        }
    }
    strip_.assign(kPageBytes * 8 * 2, 0);
    for (int plane = 0; plane < core::Planar::kPlanes; ++plane) add_plane_at(strip_, kPageBytes * 8, file.data() + static_cast<std::size_t>(plane) * kPageBytes, kPageBytes, static_cast<unsigned>(plane));
    for (std::size_t i = 0; i < palette_.size(); ++i) palette_[i] = data.byte(static_cast<std::uint16_t>(kGameOverColours + i));
    s.weapon_frame = kNone;
    s.sprite_frame = kNone;
    for (int i = 2; i < kAllSlots; ++i) s.records.set_w(static_cast<std::uint16_t>(kWeaponFrame + i * kSlotBytes + kFrame), kNone);
    place_letters(s, data);
    place_pieces(s);
    s.clock_low = 0;
}

bool GameOverScreen::fade_step() {
    flipped_ = false;
    seconds_ = kRetraceSeconds;
    if (next_fade_ >= fading_.size()) return false;
    palette_ = fading_[next_fade_++];
    return true;
}

bool GameOverScreen::step() {
    if (!fading_.empty()) return fade_step();
    game_over_step(s_, data_);
    for (int i = 0; i < kBandBytes; ++i) {
        video_.vram.copy_all_planes(wrap16(s_.back_page + i), wrap16(kBackCopy + kRowBytes * s_.fine_y + i));
    }
    core::Scene& scene = video_.scene;
    scene.kept_sprites.clear();
    scene.sprites_page = s_.back_page;
    scene.keeping_sprites = true;
    mark_sprites(s_, data_);
    scene.keeping_sprites = false;
    rise_ = s_.fine_y;
    flip_pages(s_);
    core::advance_timer(s_, core::kTicksPerFrame);
    flipped_ = true;
    seconds_ = core::ticks_to_seconds(core::kTicksPerFrame);
    read_input(s_);
    if (s_.clock_low >= kGameOverClock || s_.input_fire != 0) {
        std::vector<std::uint8_t> dac(palette_);
        dac.resize(kPaletteBytes, 0);
        fade_out_colours(dac, 16, [&] { fading_.push_back(dac); });
    }
    return true;
}

void reset_for_a_new_game(State& s) {
    Records& r = s.records;
    s.sprite_frame = 0xd;
    r.set_b(core::place::kLevelNumber, 0);
    r.set_w(0x6c0e, 0);
    r.set_w(0x6c10, 0);
    r.set_w(0x6c0c, 0);
    clear_tally_counts(r);
}

void reset_for_the_title(State& s) {
    Records& r = s.records;
    r.set_b(core::place::kLives, 2);
    r.set_b(0x6ca7, 0);
    s.weapon_reach = 0x14;
    s.weapon = 0;
    r.set_b(0x6ca8, 0);
}

void draw_credits(const State& s, const core::ProgramData& data, core::Video& video) {
    struct Line {
        std::uint16_t col;
        std::uint16_t row;
        std::uint16_t text;
    };
    constexpr std::array<Line, 9> kLines{{{1, 0x140, 0x2930}, {0xe, 0x370, 0x2955}, {4, 0x7d0, 0x2960}, {0xb, 0xa00, 0x297f}, {9, 0xe60, 0x2990}, {0xb, 0x1090, 0x29a5}, {0xf, 0x1770, 0x29b6}, {2, 0x1a40, 0x29c0}, {0, 0x1c20, 0x29e4}}};
    TextPage page(s, data, video);
    page.clear();
    for (const Line& line : kLines) {
        page.at(line.col, line.row);
        page.text(line.text);
    }
}

}  // namespace systems
