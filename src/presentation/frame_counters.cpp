// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "presentation/frame_counters.hpp"

#ifdef _WIN32
#include <windows.h>
#include <psapi.h>
#else
#include <sys/resource.h>
#endif

#include <algorithm>
#include <cstdarg>
#include <cstdio>

#include "presentation/enhance/cpu_kernels.hpp"
#include "presentation/enhance/upscale.hpp"

namespace presentation {
namespace {

constexpr double kMegabyte = 1024.0 * 1024.0;

// The value a share `part` of the way up the sorted values.
double at_share(std::vector<float> values, double part) {
    if (values.empty()) return 0.0;
    const auto at = static_cast<std::size_t>(part * static_cast<double>(values.size() - 1));
    std::nth_element(values.begin(), values.begin() + static_cast<std::ptrdiff_t>(at), values.end());
    return values[at];
}

#if defined(__GNUC__) || defined(__clang__)
std::string line(const char* format, ...) __attribute__((format(printf, 1, 2)));
#endif

std::string line(const char* format, ...) {
    char text[512];
    va_list args;
    va_start(args, format);
    std::vsnprintf(text, sizeof text, format, args);
    va_end(args);
    return std::string("frame stats: ") + text + "\n";
}

}  // namespace

void FrameCounters::add(Stage stage, double ms) {
    StageTime& s = stages_[static_cast<std::size_t>(stage)];
    ++s.calls;
    s.total_ms += ms;
    s.peak_ms = std::max(s.peak_ms, ms);
}

void FrameCounters::end_page() {
    double work = 0.0;
    for (std::size_t i = 0; i < kStages; ++i) {
        const double since = stages_[i].total_ms - at_last_page_[i];
        work += static_cast<Stage>(i) == Stage::Swap ? -since : since;  // the swap is inside the present, and is waiting
        at_last_page_[i] = stages_[i].total_ms;
    }
    work_.push_back(static_cast<float>(std::max(work, 0.0)));
    const enhance::UpscaleStats now = enhance::upscale_stats();
    const double upscaled = now.ms - upscale_at_last_page_;
    if (upscaled > peak_page_upscale_ms_) {
        peak_page_upscale_ms_ = upscaled;
        peak_page_upscale_calls_ = now.calls - upscale_calls_at_last_page_;
    }
    upscale_at_last_page_ = now.ms;
    upscale_calls_at_last_page_ = now.calls;
}

void FrameCounters::reset() {
    *this = FrameCounters{};
    enhance::reset_upscale_stats();
}

std::string FrameCounters::report(const RunPlace& place) const {
    const double pages = std::max<double>(static_cast<double>(work_.size()), 1.0);
    const auto each = [&](Stage s) { return stage(s).total_ms / pages; };
    const enhance::UpscaleStats upscaled = enhance::upscale_stats();
    std::string out;
    if (!place.display.empty()) out += line("%s", place.display.c_str());
    const auto worst = std::max_element(work_.begin(), work_.end());
    out += line("%zu pages; work a page %.2f ms at the median, %.2f at 95%%, %.2f at worst (page %td)", work_.size(), at_share(work_, 0.5), at_share(work_, 0.95),
                worst != work_.end() ? static_cast<double>(*worst) : 0.0, worst != work_.end() ? worst - work_.begin() : 0);
    out += line("a page: layers %.2f ms (peak %.2f), compose %.2f (peak %.2f, %.2f pictures), upload %.2f, present %.2f, swap %.2f", each(Stage::Layers), stage(Stage::Layers).peak_ms,
                each(Stage::Compose), stage(Stage::Compose).peak_ms, static_cast<double>(stage(Stage::Compose).calls) / pages, each(Stage::Upload),
                each(Stage::Present) - each(Stage::Swap), each(Stage::Swap));
    out += line("upscaling %.2f ms a page, summed over the cores it ran on (%lu calls in all), its worst page %.2f ms in %lu calls", upscaled.ms / pages, upscaled.calls,
                peak_page_upscale_ms_, peak_page_upscale_calls_);
    out += line("upscaling's code: %s", enhance::kernel_description().c_str());
    out += line("parts upscaled: %zu chunks, %zu sprites and front tiles, %zu bars, %zu backdrops", place.made[0], place.made[1], place.made[2], place.made[3]);
    out += line("made ahead: %zu chunks, %zu of them shown since; %zu sprite frames, %zu of them shown since", place.made_ahead, place.shown_ahead,
                place.sprites_made_ahead, place.sprites_shown_ahead);
    out += line("upscaled parts kept: %zu, %.1f MB, at most %.1f MB; peak memory %.1f MB", place.kept_parts, static_cast<double>(place.kept_bytes) / kMegabyte,
                static_cast<double>(place.kept_peak_bytes) / kMegabyte, static_cast<double>(peak_memory_bytes()) / kMegabyte);
    return out;
}

FrameCounters& frame_counters() {
    static FrameCounters counters;
    return counters;
}

std::size_t peak_memory_bytes() {
#ifdef _WIN32
    PROCESS_MEMORY_COUNTERS counters{};
    if (GetProcessMemoryInfo(GetCurrentProcess(), &counters, sizeof counters) == 0) return 0;
    return counters.PeakWorkingSetSize;
#else
    rusage usage{};
    if (getrusage(RUSAGE_SELF, &usage) != 0) return 0;
#ifdef __APPLE__
    return static_cast<std::size_t>(usage.ru_maxrss);  // bytes there
#else
    return static_cast<std::size_t>(usage.ru_maxrss) * 1024;  // kilobytes
#endif
#endif
}

}  // namespace presentation
