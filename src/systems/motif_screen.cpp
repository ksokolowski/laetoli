// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "systems/motif_screen.hpp"


#include "core/word.hpp"

namespace systems {
namespace {

using core::wrap16;

constexpr std::size_t kDataSegmentInProgram = 0xa3f0;
constexpr std::size_t kPictureBytes = 64000;
constexpr std::size_t kColourBytes = 48;
constexpr int kPlaneBytes = 0x1f40;
constexpr std::size_t kFontWords = 0x560;
constexpr std::size_t kBigFont = 0x1fe0;
constexpr std::size_t kShiftedBytes = 0x1080;
constexpr std::uint16_t kWrap = 0x1fff;
constexpr std::size_t kColours = 0xb118;
constexpr std::size_t kWobble = 0x6f90;
constexpr std::size_t kCodeKeys = 0xb068;
constexpr std::uint16_t kEnterCodeText = 0xb175, kChooseText = 0xb180, kBeginnerText = 0xb185, kExpertText = 0xb18e;
constexpr std::uint16_t kKeySpace = 0x282d, kKeyEnter = 0x2810;

// A character's place in the font, or -1 at the string's end.
int glyph_of(std::uint8_t ch) {
    if (ch == 0x20) return 0x2b;
    if (ch < 0x30) return -1;
    const int digit = ch - 0x30;
    return digit > 9 ? digit - 7 : digit;
}

// cs:9a27: a check on the three codes before this one, which then lets this one name any level: DEAD, C0DE, F00D, then the index plus one, and 0xa on for Expert.
bool last_three_are_the_makers_code(const std::array<std::uint16_t, 4>& words) {
    const std::uint16_t turned = core::rotate_left16(words[0], 2);
    const auto mixed = static_cast<std::uint16_t>((turned & 0xff) * (turned >> 8));
    const std::uint32_t wide = static_cast<std::uint32_t>(mixed ^ words[1]) * words[2];
    const auto low = static_cast<std::uint16_t>(wide);
    const auto high = static_cast<std::uint16_t>(wide >> 16);
    auto check = wrap16(low + words[1]);
    check = core::rotate_left16(check, 15);
    check = static_cast<std::uint16_t>((check & 0xff00) | core::rotate_left8(static_cast<std::uint8_t>(check), 1));
    check = static_cast<std::uint16_t>(check ^ (check >> 8) ^ words[2]);
    return low == 0x36c8 && check == 0x8bd1 && high == 0x8e71;
}

}  // namespace

std::uint8_t MotifScreen::program_byte(std::size_t at) const {
    return program_[kDataSegmentInProgram + at];
}

// cs:96d5's start: two planes of the pattern, the font shifted 8 ways, and its colours.
MotifScreen::MotifScreen(const core::GameFiles& files, core::State& s, core::Video& video, std::function<std::uint16_t(int)> code_of, bool asks_for_a_code)
    : program_(files.unpacked("PRE2")), s_(s), video_(video), code_of_(std::move(code_of)), asks_for_a_code_(asks_for_a_code), picture_(kPictureBytes), colours_(kColourBytes) {
    held_from_title_ = leave_held();
    const std::vector<std::uint8_t>& file = files.unpacked("MOTIF");
    for (int plane = 0; plane < 2; ++plane) {
        for (int i = 0; i < kPlaneBytes; ++i) video_.vram.at(plane, static_cast<std::uint16_t>(i)) = file[static_cast<std::size_t>(plane) * kPlaneBytes + static_cast<std::size_t>(i)];
    }
    pattern_.assign(static_cast<std::size_t>(kPlaneBytes) * 8, 0);
    for (std::size_t px = 0; px < pattern_.size(); ++px) {
        const int bit = 7 - static_cast<int>(px & 7);
        for (std::size_t plane = 0; plane < 2; ++plane) pattern_[px] = static_cast<std::uint8_t>(pattern_[px] | (((file[plane * kPlaneBytes + px / 8] >> bit) & 1) << plane));
    }
    shifted_font_.reserve(8 * kShiftedBytes);
    for (int shift = 0; shift < 8; ++shift) {
        for (std::size_t word = 0; word < kFontWords; ++word) {
            // The count runs a little past the file's end, into glyphs no text here uses.
            const auto font_byte = [&](std::size_t at) { return at < video_.fonts.size() ? static_cast<std::uint32_t>(video_.fonts[at]) : 0u; };
            const std::uint32_t value = font_byte(kBigFont + word * 2) << 16 | font_byte(kBigFont + word * 2 + 1) << 8;
            const std::uint32_t moved = value >> shift;
            shifted_font_.push_back(static_cast<std::uint8_t>(moved >> 16));
            shifted_font_.push_back(static_cast<std::uint8_t>(moved >> 8));
            shifted_font_.push_back(static_cast<std::uint8_t>(moved));
        }
        shifted_font_.insert(shifted_font_.end(), 0x60, 0);
    }
    for (std::size_t i = 0; i < kColourBytes; ++i) colours_[i] = program_byte(kColours + i);
}

// cs:9ae0.
void MotifScreen::scroll() {
    old_x_ = x_;
    x_ = wrap16(x_ - 4);
    wobble_ = static_cast<std::uint8_t>(wobble_ + 1);
    old_y_ = y_;
    y_ = wrap16(y_ + core::sar4(wrap16(static_cast<std::int8_t>(program_byte(kWobble + wobble_)))));
    scroll_x_ += core::as_signed(wrap16(x_ - old_x_));
    scroll_y_ += core::as_signed(wrap16(y_ - old_y_));
    shift_at_ = static_cast<std::uint16_t>((old_x_ & 7) * kShiftedBytes);
}

// cs:98a1 on: what the last pass drew is cleared from where it was, and the glyph drawn where the view now is.
void MotifScreen::draw_glyph(int glyph) {
    std::size_t from = static_cast<std::size_t>(glyph) * 0x60 + shift_at_ + 6;
    place_ = wrap16(place_ + spacing_);
    const auto base = wrap16(place_ + 0x50);
    std::uint16_t clear = wrap16(base + old_start_);
    for (int row = 0; row < 12; ++row) {
        clear &= kWrap;
        for (int i = 0; i < 3; ++i) {
            video_.vram.at(2, wrap16(clear + i)) = 0;
            video_.vram.at(3, wrap16(clear + i)) = 0;
        }
        clear = wrap16(clear + 0x28);
    }
    auto to = wrap16(base + start_);
    for (int plane = 2; plane < 4; ++plane) {
        for (int row = 0; row < 12; ++row) {
            to &= kWrap;
            for (int i = 0; i < 3; ++i) video_.vram.at(plane, wrap16(to + i)) = shifted_font_[from + static_cast<std::size_t>(i)];
            from += 3;
            to = wrap16(to + 0x28);
        }
        from += 0xc;
        to = wrap16(to - 0x1e0);
    }
}

// cs:9886, from a string in the program, or the digits entered if it's given none.
void MotifScreen::big_text(std::uint16_t at, std::size_t length) {
    for (std::size_t c = 0; c < length; ++c) {
        const int glyph = glyph_of(at != 0 ? program_byte(at + c) : shown_[c]);
        if (glyph < 0) return;
        draw_glyph(glyph);
    }
}

bool MotifScreen::leave_held() const { return s_.records.b(kKeySpace) != 0 || s_.records.b(kKeyEnter) != 0; }

// Space or Enter, which cs:991f and cs:9985 take as held, not pressed. The title starts on the same keys (cs:8e7b), and the original
// loads MOTIF and shifts its font before the first pass, which on a real machine outlasts a tap. Ours is at once, so a key still down
// from the title isn't taken until it's let go.
bool MotifScreen::leave_key() {
    const bool held = leave_held();
    if (!held) held_from_title_ = false;
    return held && !held_from_title_;
}

// cs:991f.
void MotifScreen::page_one() {
    scroll();
    spacing_ = 4;
    place_ = 0xc38;
    big_text(kChooseText, 16);
    place_ = 0x1185;
    spacing_ = 3;
    big_text(expert_ == 0 ? kBeginnerText : kExpertText, 16);
    const bool leave = leave_key();
    const std::uint8_t key = s_.any_key;
    if ((key & 0x80) != 0) return;
    if (leave) {
        leaving_ = true;
        return;
    }
    s_.any_key = 0;
    if (key == 0x48 || key == 0x4b || key == 0x4d || key == 0x50) expert_ ^= 1;
}

void MotifScreen::reset_entry() {
    shown_ = {0x5b, 0x5b, 0x5b, 0x5b};
    entry_state_ = 0;
    entered_ = 0;
}

// cs:99ca on: a digit goes on the word, and four make a code. Past the fixed check, any level's own, from cs:932f.
void MotifScreen::enter_key(std::uint8_t key) {
    s_.any_key = 0;
    const std::uint8_t ch = program_byte(kCodeKeys + key);
    if (ch == 0x2d) return;
    int digit = ch - 0x30;
    if (digit > 9) digit -= 7;
    words_[3] = static_cast<std::uint16_t>(words_[3] << 4 | (digit & 0xf));
    shown_[static_cast<std::size_t>(entered_)] = ch;
    if (++entered_ < 4) return;
    wrong_wait_ = 0;
    int found = -1;
    if (last_three_are_the_makers_code(words_) && wrap16(words_[3] - 1) <= 0x13) found = wrap16(words_[3] - 1);
    for (int index = 0; found < 0 && index <= 0x12; ++index) {
        if (code_of_(index) == words_[3]) found = index;
    }
    if (found < 0) {
        words_[0] = words_[1];
        words_[1] = words_[2];
        words_[2] = words_[3];
        entry_state_ = 1;
        return;
    }
    expert_ = found >= 0xa ? 1 : 0;
    level_ = found >= 0xa ? found - 0xa : found;
    entry_state_ = 2;
    code_taken_ = true;
}

// cs:9985.
void MotifScreen::page_two() {
    scroll();
    spacing_ = 3;
    place_ = 0xaf2;
    big_text(kEnterCodeText, 16);
    spacing_ = 4;
    place_ = 0x12c9;
    big_text(0, 4);
    if (entry_state_ == 1) {
        if (++wrong_wait_ >= 0x8c) reset_entry();
        return;
    }
    if (entry_state_ == 2) {
        leaving_ = true;
        reset_entry();
        return;
    }
    const bool leave = leave_key();
    const std::uint8_t key = s_.any_key;
    if ((key & 0x80) != 0) return;
    if (leave) {
        leaving_ = true;
        reset_entry();
        return;
    }
    enter_key(key);
}

// What cs:97f8 on does after the retrace: the page, then the columns and rows that came into view copied round.
void MotifScreen::body() {
    if (asks_for_a_code_) {
        page_two();
    } else {
        page_one();
    }
    if (((old_x_ ^ x_) & 8) != 0) {
        auto from = wrap16(start_ + 0x27);
        auto to = wrap16(from - 0x28);
        for (int row = 0; row < 0xc8; ++row) {
            from &= kWrap;
            to &= kWrap;
            video_.vram.copy_all_planes(to, from);
            from = wrap16(from + 0x28);
            to = wrap16(to + 0x28);
        }
    }
    const int moved = core::as_signed(wrap16(y_ - old_y_));
    if (moved == 0) return;
    const int rows = moved < 0 ? -moved : moved;
    std::uint16_t from = 0;
    std::uint16_t to = 0;
    if (moved > 0) {
        from = wrap16(start_ - 1);
        to = wrap16(from + 0x1f18);
    } else {
        to = wrap16(start_ - 1 - 0x28 * rows);
        from = wrap16(to + 0x1f18);
    }
    for (int i = 0; i < 0x29 * rows; ++i) {
        from &= kWrap;
        to &= kWrap;
        video_.vram.copy_all_planes(to, from);
        from = wrap16(from + 1);
        to = wrap16(to + 1);
    }
}

// For the window: the planes from the start, wrapping at 8K, with the fine pan.
void MotifScreen::draw_picture() {
    const int pan = x_ & 7;
    for (int row = 0; row < core::IndexedFrame::kHeight; ++row) {
        for (int x = 0; x < core::IndexedFrame::kWidth; ++x) {
            const int bit = x + pan;
            const auto at = static_cast<std::uint16_t>((start_ + row * 0x28 + (bit >> 3)) & kWrap);
            std::uint8_t value = 0;
            for (int plane = 0; plane < core::Planar::kPlanes; ++plane) {
                value = static_cast<std::uint8_t>(value | (((video_.vram.at(plane, at) >> (7 - (bit & 7))) & 1) << plane));
            }
            picture_[static_cast<std::size_t>(row) * core::IndexedFrame::kWidth + static_cast<std::size_t>(x)] = x < kShownWidth ? value : 0;
        }
    }
}

std::vector<std::uint8_t> MotifScreen::wide_page(int width, int height, int dx, int dy) const {
    std::vector<std::uint8_t> out(static_cast<std::size_t>(width) * static_cast<std::size_t>(height));
    const int above = (height - core::IndexedFrame::kHeight) / 2;
    for (int y = 0; y < height; ++y) wide_row(y - above, {width, dx, dy}, out.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(width));
    return out;
}

// Screen row `screen_y` of wide_page, which may be above or below the 200: the pattern only there.
void MotifScreen::wide_row(int screen_y, WideRow wide, std::uint8_t* out) const {
    constexpr int kWide = core::IndexedFrame::kWidth, kTall = core::IndexedFrame::kHeight;
    constexpr int kRepeatsDown = 0x1f18 / 0x28;  // 199 rows: the copy round in body()
    constexpr std::uint8_t kPattern = 3;  // planes 0 and 1; the text's in 2 and 3, and its colours hide what's under it
    const auto wrapped = [](int v, int n) { return ((v % n) + n) % n; };
    const int side = (wide.width - kWide) / 2;
    const bool on_rows = screen_y >= 0 && screen_y < kTall;
    const std::uint8_t* row = picture_.data() + static_cast<std::size_t>(on_rows ? screen_y : 0) * kWide;
    const std::uint8_t* tile = pattern_.data() + static_cast<std::size_t>(wrapped(screen_y + scroll_y_ + wide.dy, kRepeatsDown)) * kWide;
    for (int x = 0; x < wide.width; ++x) {
        const int on_screen = x - side;
        const bool text = on_rows && on_screen >= 0 && on_screen < kShownWidth && (row[on_screen] & ~kPattern) != 0;
        out[x] = text ? row[on_screen] : tile[wrapped(on_screen + scroll_x_ + wide.dx, kWide)];
    }
}

// cs:97a8: a pass, from one retrace to the next. False once it's over.
bool MotifScreen::step() {
    if (!first_) {
        body();
        if (leaving_) return false;
    }
    first_ = false;
    const std::uint32_t at = static_cast<std::uint32_t>(0x28 * y_) + (x_ >> 3);
    old_start_ = start_;
    start_ = static_cast<std::uint16_t>(at & kWrap);
    draw_picture();
    return true;
}

}  // namespace systems
