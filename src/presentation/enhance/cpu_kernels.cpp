// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "presentation/enhance/cpu_kernels.hpp"

#include <cstdlib>
#include <cstring>

#if defined(LAETOLI_HWDIV_KERNELS) && defined(__linux__)
#include <sys/auxv.h>
#endif

namespace enhance {
namespace {

bool cpu_has_idiva() {
#if defined(LAETOLI_HWDIV_KERNELS) && defined(__linux__)
    constexpr unsigned long kIdiva = 1UL << 17;  // HWCAP_IDIVA, arch/arm/include/uapi/asm/hwcap.h
    return (getauxval(AT_HWCAP) & kIdiva) != 0;
#else
    return false;
#endif
}

bool forced_baseline() {
    const char* e = std::getenv("LAETOLI_KERNELS");
    return e != nullptr && std::strcmp(e, "baseline") == 0;
}

}  // namespace

bool hw_divide_available() {
    static const bool available = cpu_has_idiva();
    return available;
}

bool hw_divide_kernels() {
    static const bool run = hw_divide_available() && !forced_baseline();
    return run;
}

std::string kernel_description() {
#ifndef LAETOLI_HWDIV_KERNELS
    return "baseline";
#else
    if (hw_divide_kernels()) return "hardware divide (xBRF)";
    if (hw_divide_available()) return "baseline (LAETOLI_KERNELS=baseline)";
    return "baseline (no hardware divide on this CPU)";
#endif
}

}  // namespace enhance
