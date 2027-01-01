// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include <doctest.h>

#include <string>
#include <vector>

#include "presentation/menu/menu_keys.hpp"
#include "presentation/menu/note_editor.hpp"
#include "presentation/menu/text_editor.hpp"

using namespace presentation;

namespace {

constexpr std::uint8_t kTab = 0x0f, kLeftCtrl = 0x1d, kLeftShift = 0x2a, kHome = 0x47;

void press(NoteEditor& editor, std::uint8_t code) { editor.key(code, true), editor.key(code, false); }

int letters(const std::string& run) { return static_cast<int>(run.size()); }

}  // namespace

TEST_CASE("the text keeps its lines, and the cursor moves through them") {
    TextEditor ed;
    ed.insert("hello");
    ed.newline();
    ed.insert("world");
    CHECK(ed.text() == "hello\nworld");
    CHECK(ed.row() == 1);
    CHECK(ed.col() == 5);
    ed.move(TextEditor::Move::Home);
    ed.backspace();  // joins the lines
    CHECK(ed.text() == "helloworld");
    CHECK(ed.col() == 5);
    ed.move(TextEditor::Move::End);
    ed.move(TextEditor::Move::Right);  // nowhere past the end
    CHECK(ed.col() == 10);
    ed.set_text("ab\ncdef");
    ed.move(TextEditor::Move::Up);
    CHECK(ed.row() == 0);
    CHECK(ed.col() == 2);  // the shorter line holds it
    ed.del();
    CHECK(ed.text() == "abcdef");
}

TEST_CASE("only printable text goes in, and none past the limits") {
    TextEditor ed;
    ed.insert("a\tb\xc3\xa9" "c");
    CHECK(ed.text() == "abc");
    ed.insert(std::string(TextEditor::kMostCharacters, 'x'));
    CHECK(ed.text() == "abc");  // whole, or not at all
    for (std::size_t i = 0; i < TextEditor::kMostLines + 5; ++i) ed.newline();
    CHECK(ed.lines().size() == TextEditor::kMostLines);
}

TEST_CASE("wrapping breaks at a space where it can, and the cursor finds its shown line") {
    const std::vector<ShownLine> shown = wrap_lines({"one two three", "", "abcdefghij"}, letters, 8);
    REQUIRE(shown.size() == 5);
    CHECK(shown[0].text == "one two");
    CHECK(shown[1].text == "three");
    CHECK(shown[1].start == 8);
    CHECK(shown[2].text.empty());
    CHECK(shown[3].text == "abcdefgh");  // a word wider than the line is broken
    CHECK(shown[4].text == "ij");
    CHECK(shown_cursor(shown, 0, 10).shown == 1);
    CHECK(shown_cursor(shown, 0, 10).at == 2);
    CHECK(shown_cursor(shown, 0, 7).shown == 0);  // on the space the wrap took: the end of the line before
    CHECK(shown_cursor(shown, 2, 9).shown == 4);
}

TEST_CASE("the editor: Return is a new line, Tab goes to the buttons, Esc cancels") {
    NoteEditor editor("Notes", "first");
    editor.type("!");
    press(editor, kPlacedReturn);
    editor.type("second");
    CHECK(editor.editor().text() == "first!\nsecond");
    press(editor, kTab);
    CHECK(editor.focus() == EditorFocus::Save);
    editor.type("lost");  // text goes only to the text
    CHECK(editor.editor().text() == "first!\nsecond");
    press(editor, kPlacedRight);
    CHECK(editor.focus() == EditorFocus::Cancel);
    CHECK(editor.key(kPlacedReturn, true) == EditorEnd::Cancel);
    press(editor, kPlacedLeft);
    CHECK(editor.key(kPlacedReturn, true) == EditorEnd::Save);
    CHECK(editor.key(kPlacedEscape, true) == EditorEnd::Cancel);
}

TEST_CASE("Shift+Tab goes back, and Ctrl+Return saves from the text") {
    NoteEditor editor("Notes", "");
    editor.key(kLeftShift, true);
    press(editor, kTab);
    CHECK(editor.focus() == EditorFocus::Cancel);
    editor.key(kLeftShift, false);
    press(editor, kTab);
    CHECK(editor.focus() == EditorFocus::Text);
    press(editor, kHome);
    editor.key(kLeftCtrl, true);
    CHECK(editor.key(kPlacedReturn, true) == EditorEnd::Save);
    editor.key(kLeftCtrl, false);
    CHECK(editor.key(kPlacedReturn, true) == EditorEnd::None);
    CHECK(editor.editor().lines().size() == 2);
}

TEST_CASE("the editor's page is drawn in the game's font: the slab, its field and the caret") {
    const std::vector<std::uint8_t> no_font;
    MenuText text;
    text.body.fonts = &no_font;
    text.header = text.body;
    NoteEditor editor("Notes", "");
    MenuCanvas canvas;
    draw_note_editor(canvas, text, editor);
    const auto at = [&](int x, int y) { return canvas.pixels[static_cast<std::size_t>(y) * MenuCanvas::kWidth + static_cast<std::size_t>(x)]; };
    CHECK(at(2, 2) == menu_colour::kPauseDim);
    CHECK(at(10, 10) == menu_colour::kSlab);
    CHECK(at(100, 100) == menu_colour::kField);
    CHECK(at(21, 40) == menu_colour::kSelected);  // the caret, at the field's start
}
