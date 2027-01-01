// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "presentation/menu/text_editor.hpp"

#include <algorithm>
#include <iterator>

namespace presentation {
namespace {

bool printable(char c) { return c >= 0x20 && c <= 0x7e; }

}  // namespace

std::size_t TextEditor::size() const {
    std::size_t n = lines_.size() - 1;
    for (const std::string& line : lines_) n += line.size();
    return n;
}

void TextEditor::set_text(const std::string& text) {
    lines_.assign(1, "");
    row_ = col_ = 0;
    for (const char c : text) {
        if (c == '\n') newline();
        else insert(std::string(1, c));
    }
}

std::string TextEditor::text() const {
    std::string out;
    for (std::size_t i = 0; i < lines_.size(); ++i) out += (i > 0 ? "\n" : "") + lines_[i];
    return out;
}

void TextEditor::insert(const std::string& typed) {
    std::string kept;
    std::copy_if(typed.begin(), typed.end(), std::back_inserter(kept), printable);
    if (kept.empty() || size() + kept.size() > kMostCharacters) return;
    lines_[row_].insert(col_, kept);
    col_ += kept.size();
}

void TextEditor::newline() {
    if (lines_.size() >= kMostLines || size() >= kMostCharacters) return;
    std::string tail = lines_[row_].substr(col_);
    lines_[row_].erase(col_);
    lines_.insert(lines_.begin() + static_cast<std::ptrdiff_t>(row_) + 1, std::move(tail));
    ++row_;
    col_ = 0;
}

void TextEditor::backspace() {
    if (col_ > 0) {
        lines_[row_].erase(--col_, 1);
    } else if (row_ > 0) {
        col_ = lines_[row_ - 1].size();
        lines_[row_ - 1] += lines_[row_];
        lines_.erase(lines_.begin() + static_cast<std::ptrdiff_t>(row_));
        --row_;
    }
}

void TextEditor::del() {
    if (col_ < lines_[row_].size()) {
        lines_[row_].erase(col_, 1);
    } else if (row_ + 1 < lines_.size()) {
        lines_[row_] += lines_[row_ + 1];
        lines_.erase(lines_.begin() + static_cast<std::ptrdiff_t>(row_) + 1);
    }
}

void TextEditor::move(Move to) {
    const std::size_t last_row = lines_.size() - 1;
    switch (to) {
        case Move::Left:
            if (col_ > 0) --col_;
            else if (row_ > 0) col_ = lines_[--row_].size();
            break;
        case Move::Right:
            if (col_ < lines_[row_].size()) ++col_;
            else if (row_ < last_row) ++row_, col_ = 0;
            break;
        case Move::Up:
            if (row_ > 0) --row_;
            break;
        case Move::Down:
            if (row_ < last_row) ++row_;
            break;
        case Move::Home: col_ = 0; break;
        case Move::End: col_ = lines_[row_].size(); break;
    }
    col_ = std::min(col_, lines_[row_].size());
}

namespace {

// The most of `line` from `from` that fits, at least a character.
std::size_t fitting(const std::string& line, std::size_t from, const std::function<int(const std::string&)>& width_of, int width) {
    std::size_t n = 1;
    while (from + n < line.size() && width_of(line.substr(from, n + 1)) <= width) ++n;
    return n;
}

}  // namespace

std::vector<ShownLine> wrap_lines(const std::vector<std::string>& lines, const std::function<int(const std::string&)>& width_of, int width) {
    std::vector<ShownLine> out;
    for (std::size_t at = 0; at < lines.size(); ++at) {
        const std::string& line = lines[at];
        std::size_t from = 0;
        while (true) {
            if (width_of(line.substr(from)) <= width) {
                out.push_back({line.substr(from), at, from});
                break;
            }
            const std::size_t n = fitting(line, from, width_of, width);
            const std::size_t space = line.rfind(' ', from + n);
            const bool at_space = space != std::string::npos && space > from;
            const std::size_t take = at_space ? space - from : n;
            out.push_back({line.substr(from, take), at, from});
            from += at_space ? take + 1 : take;
        }
    }
    return out;
}

// The first shown line of the cursor's that reaches it: so a cursor on a space the wrap took is at the end of the line before.
ShownCursor shown_cursor(const std::vector<ShownLine>& shown, std::size_t row, std::size_t col) {
    ShownCursor out;
    for (std::size_t i = 0; i < shown.size(); ++i) {
        if (shown[i].line != row) continue;
        out = {i, std::min(col - std::min(col, shown[i].start), shown[i].text.size())};
        if (col <= shown[i].start + shown[i].text.size()) return out;
    }
    return out;
}

}  // namespace presentation
