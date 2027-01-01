// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

namespace app {

// First thing in main(): standard output as bytes, a "\n" written never a "\r\n" read, and SDL told main() is the program's own.
void start_process();

}  // namespace app
