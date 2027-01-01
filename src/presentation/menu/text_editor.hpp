// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

namespace presentation {

// Text of several lines and a cursor in it, as Olduvai's report editor has: no drawing, no keys. Printable ASCII only, which every
// face we have can draw, so a character is a byte. Input that would pass either limit is dropped whole.
class TextEditor {
public:
    static constexpr std::size_t kMostCharacters = 2000;
    static constexpr std::size_t kMostLines = 60;

    enum class Move { Left, Right, Up, Down, Home, End };

    void set_text(const std::string& text);
    std::string text() const;
    void insert(const std::string& typed);  // at the cursor; what isn't printable is left out
    void newline();
    void backspace();
    void del();
    void move(Move to);

    std::size_t row() const { return row_; }
    std::size_t col() const { return col_; }
    const std::vector<std::string>& lines() const { return lines_; }

private:
    std::size_t size() const;  // with a character for each line break
    std::vector<std::string> lines_{""};
    std::size_t row_ = 0;
    std::size_t col_ = 0;
};

// A line as it's shown, wrapped to a width: which line it's from and where in it it starts. Wrapping only shows; the text keeps the
// breaks that were typed. A word wider than the width is broken.
struct ShownLine {
    std::string text;
    std::size_t line = 0;
    std::size_t start = 0;
};

std::vector<ShownLine> wrap_lines(const std::vector<std::string>& lines, const std::function<int(const std::string&)>& width_of, int width);

// The shown line the cursor's on, and how far into it.
struct ShownCursor {
    std::size_t shown = 0;
    std::size_t at = 0;
};

ShownCursor shown_cursor(const std::vector<ShownLine>& shown, std::size_t row, std::size_t col);

}  // namespace presentation
