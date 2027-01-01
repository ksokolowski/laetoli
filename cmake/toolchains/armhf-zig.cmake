# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
# 32-bit ARM handhelds (the Powkiddy A12 and A13), scheduled for the Cortex-A7 but without its hardware divide, so the binary runs on
# an A8 or A9 too. LAETOLI_HWDIV_CPU_FLAGS is the same core with it, for the copy of xBRF picked at run time where the CPU has it
# (src/presentation/enhance/cpu_kernels.hpp). zig-linux.cmake says what it needs.
set(LAETOLI_ZIG_TRIPLE "arm-linux-gnueabihf.2.17")
set(LAETOLI_ZIG_PREFIX "arm-linux-gnueabihf")
set(LAETOLI_ZIG_PROCESSOR "arm")
set(LAETOLI_ZIG_CPU "cortex_a7-hwdiv_arm-hwdiv")
set(LAETOLI_HWDIV_CPU_FLAGS "-mcpu=cortex_a7")
include("${CMAKE_CURRENT_LIST_DIR}/zig-linux.cmake")
