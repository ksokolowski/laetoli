// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstdint>
#include <string>

#include "presentation/menu/menu_draw.hpp"
#include "presentation/menu/text_editor.hpp"

namespace presentation {

enum class EditorFocus { Text, Save, Cancel };
enum class EditorEnd { None, Save, Cancel };

// A page of its own for writing a few lines, as Olduvai's report editor: the text, then Save and Cancel. Return is a new line in the
// text and presses a button on one; Tab goes round them, Shift+Tab back; Ctrl+Return saves from anywhere; Esc cancels.
class NoteEditor {
public:
    NoteEditor(std::string title, const std::string& text);

    // A key by its place, pressed or let go: the menu's codes. Ctrl and Shift are followed through their let-go.
    EditorEnd key(std::uint8_t code, bool pressed);
    // What the keyboard typed, as text.
    void type(const std::string& typed);

    const std::string& title() const { return title_; }
    const TextEditor& editor() const { return editor_; }
    EditorFocus focus() const { return focus_; }

private:
    EditorEnd press(std::uint8_t code);
    void edit(std::uint8_t code);

    std::string title_;
    TextEditor editor_;
    EditorFocus focus_ = EditorFocus::Text;
    bool ctrl_ = false;
    bool shift_ = false;
};

// The editor over the whole of the game's 320 by 200, at origin_x in a wider picture.
void draw_note_editor(Canvas& canvas, const MenuText& text, const NoteEditor& editor, int origin_x = 0);

}  // namespace presentation
