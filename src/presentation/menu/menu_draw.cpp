// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "presentation/menu/menu_draw.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cstddef>

#include "presentation/menu/menu_bone.hpp"
#include "presentation/menu/menu_data.hpp"

namespace presentation {
namespace {

constexpr std::size_t kGlyphBytes = 0x30, kRows = kCharHeight, kPlanes = 4;
constexpr std::uint8_t kFontBackground = 1;  // every cell of the font is filled with it
constexpr int kBrightest = 15;
constexpr int kDimmest = 5;

// Olduvai's menu, its sizes in the game's pixels: a slab in the middle, its header, and rows with the pointer and the values.
constexpr int kPad = 9, kRowsShown = 12;
constexpr int kHeaderHeight = 16, kRowHeight = 11;            // Olduvai's, for a face of 8 or less
constexpr int kBitmapHeaderHeight = 18, kBitmapRowHeight = 13;  // the game's font is 12 high
constexpr int kSlabWidth = 212, kLabelIn = 24, kValueIn = 10, kGap = 16, kSlotWidth = 80, kEdgeRoom = 4;
// Binding rows have two value columns; this much more room keeps the first clear of the labels.
constexpr int kBindingRoom = 36;
constexpr int kTitleCapPercent = 170;  // the title's header, as Olduvai's

using namespace menu_colour;

// The font's order, past the digits.
constexpr std::array<char, 5> kFontMarks = {'!', '?', '.', '$', '_'};
constexpr int kFontFirstLetter = 15;

// Marks the font hasn't got, which a path or a version needs. Ours, a row to a byte.
struct OwnMark {
    char c;
    std::array<std::uint8_t, kRows> rows;
};
constexpr std::array<OwnMark, 9> kOwnMarks = {{
    {'-', {0, 0, 0, 0, 0, 0x7e, 0x7e, 0, 0, 0, 0, 0}},
    {'/', {0, 0x06, 0x06, 0x0c, 0x0c, 0x18, 0x18, 0x30, 0x30, 0x60, 0x60, 0}},
    {':', {0, 0, 0x18, 0x18, 0, 0, 0, 0x18, 0x18, 0, 0, 0}},
    {',', {0, 0, 0, 0, 0, 0, 0, 0, 0x18, 0x18, 0x30, 0}},
    {'\'', {0, 0x18, 0x18, 0x30, 0, 0, 0, 0, 0, 0, 0, 0}},
    {'(', {0, 0x0c, 0x18, 0x30, 0x30, 0x30, 0x30, 0x30, 0x18, 0x0c, 0, 0}},
    {')', {0, 0x30, 0x18, 0x0c, 0x0c, 0x0c, 0x0c, 0x0c, 0x18, 0x30, 0, 0}},
    {'+', {0, 0, 0, 0x18, 0x18, 0x7e, 0x7e, 0x18, 0x18, 0, 0, 0}},
    {'>', {0, 0x60, 0x30, 0x18, 0x0c, 0x06, 0x0c, 0x18, 0x30, 0x60, 0, 0}},
}};

int font_glyph(char raw) {
    const char c = static_cast<char>(std::toupper(static_cast<unsigned char>(raw)));
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'Z') return kFontFirstLetter + (c - 'A');
    // An index, not an iterator kept: std::array's is a pointer in libc++ and a class in MSVC's library.
    const auto at = static_cast<std::size_t>(std::find(kFontMarks.begin(), kFontMarks.end(), c) - kFontMarks.begin());
    return at < kFontMarks.size() ? static_cast<int>(at) + 10 : -1;
}

std::uint32_t scaled(std::uint32_t colour, int value) {
    const auto part = [&](int shift) { return ((colour >> shift & 0xffu) * static_cast<std::uint32_t>(value) / kBrightest) << shift; };
    return 0xff000000u | part(16) | part(8) | part(0);
}

void put(Canvas& canvas, int x, int y, std::uint32_t colour) { canvas.pixel(x, y, colour); }

void draw_own_mark(Canvas& canvas, const OwnMark& mark, int x, int y, std::uint32_t colour) {
    for (int row = 0; row < kCharHeight; ++row) {
        for (int bit = 0; bit < kCharWidth; ++bit) {
            if ((mark.rows[static_cast<std::size_t>(row)] & (0x80 >> bit)) != 0) put(canvas, x + bit, y + row, colour);
        }
    }
}

// The font's own shading stays, as a brightness: its values run from kDimmest at the top of a letter to kBrightest at the foot.
void draw_glyph(Canvas& canvas, const std::vector<std::uint8_t>& fonts, int glyph, int x, int y, std::uint32_t colour) {
    const std::size_t from = static_cast<std::size_t>(glyph) * kGlyphBytes;
    if (from + kGlyphBytes > fonts.size()) return;
    for (std::size_t row = 0; row < kRows; ++row) {
        for (int bit = 0; bit < kCharWidth; ++bit) {
            int value = 0;
            for (std::size_t plane = 0; plane < kPlanes; ++plane) {
                if ((fonts[from + plane * kRows + row] & (0x80 >> bit)) != 0) value |= 1 << plane;
            }
            if (value != kFontBackground) put(canvas, x + bit, y + static_cast<int>(row), scaled(colour, std::max(value, kDimmest)));
        }
    }
}

int bitmap_width(const std::string& text) { return static_cast<int>(text.size()) * kCharWidth; }

// Where everything goes, in the game's pixels.
struct Layout {
    int slab_x = 0, slab_y = 0, slab_w = 0, slab_h = 0;
    int header_h = kHeaderHeight;
    int row_h = kRowHeight;
    int label_x = 0, value_right = 0, value_col = 0;
    int first = 0, last = 0;  // the rows shown
};

bool is_title(const Menu& menu) { return menu.current_screen() == kScreenTitle; }

// The title's header is bigger, in the game's gold, as Olduvai's carries its name in its own colours.
TextFace header_face(const MenuText& text, const Menu& menu) {
    TextFace face = text.header;
    if (is_title(menu) && face.hd_ready()) face.cap_px = face.cap_px * kTitleCapPercent / 100;
    return face;
}

int row_width(const MenuText& text, const MenuRow& row, int slot_w) {
    int w = kLabelIn + text.body.width_of(row.label) + kValueIn;
    if (row.value) w += kGap + text.body.width_of(*row.value);
    if (row.value2) w += kGap + slot_w + kBindingRoom;
    return w;
}

Layout layout_of(const Canvas& canvas, const MenuText& text, const Menu& menu, const std::vector<MenuRow>& rows, int origin_x) {
    Layout l;
    int slot_w = 0;
    for (const MenuRow& r : rows) {
        if (r.value2) slot_w = std::max({slot_w, kSlotWidth, text.body.width_of(*r.value2)});
    }
    l.slab_w = std::max(kSlabWidth, header_face(text, menu).width_of(menu.header()) + 2 * kLabelIn);
    for (const MenuRow& r : rows) l.slab_w = std::max(l.slab_w, row_width(text, r, slot_w));
    l.slab_w = std::min(l.slab_w, MenuCanvas::kWidth - 2 * kEdgeRoom);
    const int count = static_cast<int>(rows.size());
    l.first = std::clamp(menu.cursor() - kRowsShown + 1, 0, std::max(0, count - kRowsShown));
    l.last = std::min(l.first + kRowsShown, count);
    l.row_h = row_height(text.body);
    if (!text.header.hd_ready()) l.header_h = kBitmapHeaderHeight;
    if (is_title(menu) && text.header.hd_ready()) l.header_h = kHeaderHeight * kTitleCapPercent / 100;
    l.slab_h = 2 * kPad + l.header_h + (l.last - l.first) * l.row_h;
    l.slab_x = origin_x + (MenuCanvas::kWidth - l.slab_w) / 2;
    l.slab_y = std::max(0, (canvas.height - l.slab_h) / 2);
    l.label_x = l.slab_x + kLabelIn;
    l.value_right = l.slab_x + l.slab_w - kValueIn;
    l.value_col = slot_w > 0 ? l.value_right - slot_w - kGap : l.value_right;
    return l;
}

// A value's colour: faint on a row that can't be chosen, or an empty slot; green in the binding slot being changed.
std::uint32_t value_colour(const MenuRow& row, const std::string& value, int slot, bool chosen) {
    if (chosen && row.column == slot) return kAccent;
    if (!row.selectable || value == "---") return kFaint;
    return kValue;
}

// A line too long for its room shows its end, after three dots: a path's file and a folder's last part are what tell it apart.
std::string fitted_line(const TextFace& face, const std::string& line, int room) {
    if (face.width_of(line) <= room) return line;
    for (std::size_t cut = 1; cut < line.size(); ++cut) {
        std::string shown = "..." + line.substr(cut);
        if (face.width_of(shown) <= room) return shown;
    }
    return "...";
}

int line_room(const Layout& l) { return l.slab_x + l.slab_w - kEdgeRoom - l.label_x; }

void draw_right(Canvas& canvas, const TextFace& face, int right, int y, const std::string& value, std::uint32_t colour) {
    face.draw(canvas, right - face.width_of(value), y, value, menu_style(colour));
}

void draw_row(Canvas& canvas, const MenuText& text, const MenuRow& row, const Layout& l, int y, bool at_cursor) {
    const bool chosen = at_cursor && row.selectable;
    if (chosen) {
        const float cap = text.body.hd_ready() ? static_cast<float>(text.body.cap_px) : 10.0f * static_cast<float>(canvas.scale);
        draw_bone(canvas, static_cast<float>(l.label_x * canvas.scale) - cap * 0.45f, row_middle(text.body, y, canvas.scale), cap);
    }
    text.body.draw(canvas, l.label_x, y, row.label, menu_style(!row.selectable ? kFaint : chosen ? kSelected : kText));
    if (!row.value) return;
    if (row.label.empty()) {  // a row of only a value is a line of text, and reads from the left
        text.body.draw(canvas, l.label_x, y, fitted_line(text.body, *row.value, line_room(l)), menu_style(kText));
        return;
    }
    if (row.value2) draw_right(canvas, text.body, l.value_col, y, *row.value, value_colour(row, *row.value, 0, chosen));
    draw_right(canvas, text.body, l.value_right, y, row.value2.value_or(*row.value), value_colour(row, row.value2.value_or(*row.value), row.value2 ? 1 : 0, chosen));
}

void draw_header(Canvas& canvas, const MenuText& text, const Menu& menu, const Layout& l) {
    const TextFace face = header_face(text, menu);
    const int x = l.slab_x + (l.slab_w - face.width_of(menu.header())) / 2;
    face.draw(canvas, x, l.slab_y + kPad, menu.header(), is_title(menu) ? text_style::kBanner : menu_style(kHeader));
}

}  // namespace

TextStyle menu_style(std::uint32_t colour) { return TextStyle{colour, colour, colour, 0.5f, kEdge, 0, 0, 0, colour}; }

int row_height(const TextFace& face) { return face.hd_ready() ? kRowHeight : kBitmapRowHeight; }

float row_middle(const TextFace& face, int y, int scale) {
    if (face.hd_ready()) return static_cast<float>(y * scale + face.top_px) + static_cast<float>(face.cap_px) / 2.0f;
    return (static_cast<float>(y) + kCharHeight / 2.0f) * static_cast<float>(scale);
}

int TextFace::width_of(const std::string& text) const {
    if (hd_ready()) return (hd->measure(text, cap_px) + scale - 1) / scale;
    return bitmap_width(text);
}

void TextFace::draw(Canvas& canvas, int x, int y, const std::string& text, const TextStyle& style) const {
    if (hd_ready()) {
        const int baseline = y * canvas.scale + top_px + cap_px;
        hd->draw(canvas, x * canvas.scale, baseline, text, style, cap_px);
        return;
    }
    if (fonts == nullptr) return;
    for (const char raw : text) {
        const int glyph = font_glyph(raw);
        if (glyph >= 0) {
            draw_glyph(canvas, *fonts, glyph, x, y, style.flat);
        } else {
            const auto own = static_cast<std::size_t>(std::find_if(kOwnMarks.begin(), kOwnMarks.end(), [&](const OwnMark& m) { return m.c == raw; }) - kOwnMarks.begin());
            if (own < kOwnMarks.size()) draw_own_mark(canvas, kOwnMarks[own], x, y, style.flat);
        }
        x += kCharWidth;
    }
}

void draw_text(Canvas& canvas, const std::vector<std::uint8_t>& fonts, int x, int y, const std::string& text, std::uint32_t colour) {
    TextFace face;
    face.fonts = &fonts;
    face.draw(canvas, x, y, text, TextStyle{0, 0, 0, 0.5f, 0, 0, 0, 0, colour});
}

MenuSpans menu_spans(const Canvas& canvas, const MenuText& text, const Menu& menu, int origin_x) {
    MenuSpans out;
    if (!menu.is_open()) return out;
    const std::vector<MenuRow> rows = menu.rows();
    const Layout l = layout_of(canvas, text, menu, rows, origin_x);
    out.slab = {l.slab_x, l.slab_x + l.slab_w};
    const TextFace head = header_face(text, menu);
    const int head_x = l.slab_x + (l.slab_w - head.width_of(menu.header())) / 2;
    out.header = {head_x, head_x + head.width_of(menu.header())};
    for (int i = l.first; i < l.last; ++i) {
        const MenuRow& row = rows[static_cast<std::size_t>(i)];
        RowSpans s;
        s.label_text = row.label;
        s.label = {l.label_x, l.label_x + text.body.width_of(row.label)};
        if (row.value && row.label.empty()) {
            s.label = {l.label_x, l.label_x + text.body.width_of(fitted_line(text.body, *row.value, line_room(l)))};  // a line of text, from the left
        } else if (row.value) {
            const std::string& last = row.value2.value_or(*row.value);
            s.value2 = {l.value_right - text.body.width_of(last), l.value_right};
            if (row.value2) s.value = {l.value_col - text.body.width_of(*row.value), l.value_col};
        }
        if (!row.value2) std::swap(s.value, s.value2);  // a single value is `value`
        out.rows.push_back(std::move(s));
    }
    return out;
}

void draw_menu(Canvas& canvas, const MenuText& text, const Menu& menu, int origin_x, bool dim) {
    canvas.fill(dim ? kPauseDim : 0);
    if (!menu.is_open()) return;
    const std::vector<MenuRow> rows = menu.rows();
    const Layout l = layout_of(canvas, text, menu, rows, origin_x);
    canvas.bar(l.slab_x, l.slab_y, l.slab_w, l.slab_h, kSlab);
    draw_header(canvas, text, menu, l);
    const int top = l.slab_y + kPad + l.header_h;
    for (int i = l.first; i < l.last; ++i) draw_row(canvas, text, rows[static_cast<std::size_t>(i)], l, top + (i - l.first) * l.row_h, i == menu.cursor());
}

}  // namespace presentation
