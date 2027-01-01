// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <string>

#include "app/key_log.hpp"
#include "app/session.hpp"
#include "presentation/picture.hpp"

namespace app {

// The page as a PNG, with what's drawn over it, if anything: 320 by 200 of ARGB.
bool write_png(const std::string& path, const core::IndexedFrame& frame, const std::vector<std::uint8_t>& palette, const std::uint32_t* overlay = nullptr);

// A picture of any size, as RGBA: Enhanced's.
bool write_png_rgba(const std::string& path, const presentation::Picture& picture);

// A directory under the data directory, reports/<time>_level<N>/, with report.md, screen.png and keys.jsonl. Returns it, or an empty string if it couldn't.
std::string write_bug_report(const Session& game, const KeyLog& log, const std::string& why, const ReportForm* form = nullptr);

}  // namespace app
