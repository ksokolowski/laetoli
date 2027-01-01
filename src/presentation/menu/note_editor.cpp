// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "presentation/menu/note_editor.hpp"

#include <algorithm>
#include <utility>
#include <vector>

#include "presentation/menu/menu_bone.hpp"
#include "presentation/menu/menu_keys.hpp"

namespace presentation {
namespace {

using namespace menu_colour;

constexpr std::uint8_t kTab = 0x0f, kHome = 0x47, kEnd = 0x4f, kKeypadEnter = 0x63;
constexpr std::uint8_t kLeftCtrl = 0x1d, kRightCtrl = 0x61, kLeftShift = 0x2a, kRightShift = 0x36;

// The page, in the game's pixels: Olduvai's slab over nearly all of it, a field for the text, the buttons and a hint at the foot.
constexpr int kEdge = 8, kPad = 9, kFieldPad = 4, kHeaderHeight = 18, kFootHeight = 30, kButtonIn = 24, kButtonGap = 32;
constexpr const char* kHint = "Tab: buttons   Ctrl+Return: save";

EditorFocus next(EditorFocus focus, bool back) {
    switch (focus) {
        case EditorFocus::Text: return back ? EditorFocus::Cancel : EditorFocus::Save;
        case EditorFocus::Save: return back ? EditorFocus::Text : EditorFocus::Cancel;
        case EditorFocus::Cancel: return back ? EditorFocus::Save : EditorFocus::Text;
    }
    return focus;
}

// A run's width in our pixels, as the face draws it.
int pixels_of(const TextFace& face, const std::string& text, int scale) {
    if (face.hd_ready()) return face.hd->measure(text, face.cap_px);
    return static_cast<int>(text.size()) * kCharWidth * scale;
}

struct Page {
    int x = 0, y = 0, w = 0, h = 0;
    int field_x = 0, field_y = 0, field_w = 0, field_h = 0;
    int row_h = 0, rows = 0;
};

Page page_of(const Canvas& canvas, const MenuText& text, int origin_x) {
    Page p;
    p.x = origin_x + kEdge;
    p.y = std::max(0, (canvas.height - MenuCanvas::kHeight) / 2) + kEdge;
    p.w = MenuCanvas::kWidth - 2 * kEdge;
    p.h = std::min(canvas.height, MenuCanvas::kHeight) - 2 * kEdge;
    p.field_x = p.x + kPad;
    p.field_y = p.y + kPad + kHeaderHeight;
    p.field_w = p.w - 2 * kPad;
    p.field_h = p.h - kPad - kHeaderHeight - kFootHeight;
    p.row_h = row_height(text.body);
    p.rows = (p.field_h - 2 * kFieldPad) / p.row_h;
    return p;
}

void draw_caret(Canvas& canvas, const TextFace& face, const Page& p, int y, const std::string& before) {
    const int s = canvas.scale;
    const int x = (p.field_x + kFieldPad) * s + pixels_of(face, before, s);
    const int top = y * s + s, bottom = (y + p.row_h) * s - s;
    for (int py = top; py < bottom; ++py) {
        for (int px = x; px < x + std::max(1, s / 2); ++px) canvas.pixel(px, py, kSelected);
    }
}

void draw_field(Canvas& canvas, const MenuText& text, const NoteEditor& editor, const Page& p) {
    canvas.bar(p.field_x, p.field_y, p.field_w, p.field_h, kField);
    const TextFace& face = text.body;
    const int s = canvas.scale;
    const TextEditor& ed = editor.editor();
    const auto width_of = [&](const std::string& run) { return pixels_of(face, run, s); };
    const std::vector<ShownLine> shown = wrap_lines(ed.lines(), width_of, (p.field_w - 2 * kFieldPad) * s);
    const ShownCursor cursor = shown_cursor(shown, ed.row(), ed.col());
    const auto rows = static_cast<std::size_t>(std::max(1, p.rows));
    const std::size_t top = cursor.shown < rows ? 0 : cursor.shown - rows + 1;
    for (std::size_t i = top; i < std::min(shown.size(), top + rows); ++i) {
        const int y = p.field_y + kFieldPad + static_cast<int>(i - top) * p.row_h;
        face.draw(canvas, p.field_x + kFieldPad, y, shown[i].text, menu_style(kText));
        if (i == cursor.shown && editor.focus() == EditorFocus::Text) draw_caret(canvas, face, p, y, shown[i].text.substr(0, cursor.at));
    }
}

void draw_foot(Canvas& canvas, const MenuText& text, const NoteEditor& editor, const Page& p) {
    const TextFace& face = text.body;
    const int y = p.field_y + p.field_h + 3;
    const int save_x = p.field_x + kButtonIn, cancel_x = save_x + face.width_of("Save") + kButtonGap;
    const std::pair<EditorFocus, int> chosen[] = {{EditorFocus::Save, save_x}, {EditorFocus::Cancel, cancel_x}};
    for (const auto& [focus, x] : chosen) {
        if (editor.focus() != focus) continue;
        const float cap = face.hd_ready() ? static_cast<float>(face.cap_px) : 10.0f * static_cast<float>(canvas.scale);
        draw_bone(canvas, static_cast<float>(x * canvas.scale) - cap * 0.45f, row_middle(face, y, canvas.scale), cap);
    }
    face.draw(canvas, save_x, y, "Save", menu_style(editor.focus() == EditorFocus::Save ? kSelected : kText));
    face.draw(canvas, cancel_x, y, "Cancel", menu_style(editor.focus() == EditorFocus::Cancel ? kSelected : kText));
    face.draw(canvas, p.field_x + p.field_w - face.width_of(kHint), y + row_height(face), kHint, menu_style(kFaint));
}

}  // namespace

NoteEditor::NoteEditor(std::string title, const std::string& text) : title_(std::move(title)) { editor_.set_text(text); }

EditorEnd NoteEditor::key(std::uint8_t code, bool pressed) {
    if (code == kLeftCtrl || code == kRightCtrl) ctrl_ = pressed;
    if (code == kLeftShift || code == kRightShift) shift_ = pressed;
    return pressed ? press(code) : EditorEnd::None;
}

EditorEnd NoteEditor::press(std::uint8_t code) {
    const bool enter = code == kPlacedReturn || code == kKeypadEnter;
    if (code == kPlacedEscape) return EditorEnd::Cancel;
    if (enter && ctrl_) return EditorEnd::Save;
    if (code == kTab) {
        focus_ = next(focus_, shift_);
        return EditorEnd::None;
    }
    if (focus_ == EditorFocus::Text) {
        edit(code);
        return EditorEnd::None;
    }
    if (code == kPlacedLeft || code == kPlacedRight) focus_ = focus_ == EditorFocus::Save ? EditorFocus::Cancel : EditorFocus::Save;
    if (code == kPlacedUp) focus_ = EditorFocus::Text;
    if (!enter) return EditorEnd::None;
    return focus_ == EditorFocus::Save ? EditorEnd::Save : EditorEnd::Cancel;
}

void NoteEditor::edit(std::uint8_t code) {
    using Move = TextEditor::Move;
    switch (code) {
        case kPlacedReturn:
        case kKeypadEnter: editor_.newline(); break;
        case kPlacedBackspace: editor_.backspace(); break;
        case kPlacedDelete: editor_.del(); break;
        case kPlacedLeft: editor_.move(Move::Left); break;
        case kPlacedRight: editor_.move(Move::Right); break;
        case kPlacedUp: editor_.move(Move::Up); break;
        case kPlacedDown: editor_.move(Move::Down); break;
        case kHome: editor_.move(Move::Home); break;
        case kEnd: editor_.move(Move::End); break;
        default: break;
    }
}

void NoteEditor::type(const std::string& typed) {
    if (focus_ == EditorFocus::Text && !ctrl_) editor_.insert(typed);
}

void draw_note_editor(Canvas& canvas, const MenuText& text, const NoteEditor& editor, int origin_x) {
    canvas.fill(kPauseDim);
    const Page p = page_of(canvas, text, origin_x);
    canvas.bar(p.x, p.y, p.w, p.h, kSlab);
    const TextFace& head = text.header;
    head.draw(canvas, p.x + (p.w - head.width_of(editor.title())) / 2, p.y + kPad - 2, editor.title(), menu_style(kHeader));
    draw_field(canvas, text, editor, p);
    draw_foot(canvas, text, editor, p);
}

}  // namespace presentation
