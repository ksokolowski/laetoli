# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
# 64-bit ARM handhelds (the TrimUI Smart Pro, RK3566 devices), tuned for the Cortex-A53. zig-linux.cmake says what it needs.
set(LAETOLI_ZIG_TRIPLE "aarch64-linux-gnu.2.17")
set(LAETOLI_ZIG_PREFIX "aarch64-linux")
set(LAETOLI_ZIG_PROCESSOR "aarch64")
set(LAETOLI_ZIG_CPU "cortex_a53")
include("${CMAKE_CURRENT_LIST_DIR}/zig-linux.cmake")
