// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
// Code with a copy for one kind of CPU, picked once at run time. The armhf build has no hardware integer divide, so it runs on a
// Cortex-A8 or A9; where the CPU has the instruction (the kernel's IDIVA: the A7, the A15, every 64-bit core in 32-bit state), the
// divide-heavy scaler runs a copy built with it. Each copy gives the other's bytes; test_xbrf holds that.
#pragma once

#include <string>

namespace enhance {

// The hardware-divide copies are in this build and the CPU runs them.
bool hw_divide_available();

// They run: available, and LAETOLI_KERNELS=baseline doesn't turn them off.
bool hw_divide_kernels();

// Which copies run, and why not the others, for the frame stats and bug reports.
std::string kernel_description();

}  // namespace enhance
