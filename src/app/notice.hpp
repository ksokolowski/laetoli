// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <string>
#include <vector>

namespace app {

// A page of text on the whole screen, for where no message box can be shown, as a handheld's KMSDRM has none: Olduvai's. The first
// line in gold, the rest grey, the block centred on a dark ground, its size fitted to the screen. Any key or button closes it, after
// 700 ms, or two minutes do. LAETOLI_NOFILES_SHOT=<png> writes it there, 1024 by 600, instead. False when it couldn't be shown.
bool show_text_screen(const std::vector<std::string>& lines);

// Words to lines of at most `width` characters, for the page above. A line break in the text is kept.
std::vector<std::string> wrapped(const std::string& text, std::size_t width);

}  // namespace app
