// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace presentation {

// What a run's pictures cost, by stage, as Olduvai's FrameStats: the timedemo's report and --frame-stats read it. The process's own,
// as the upscaler's counters are (enhance::upscale_stats), so no stage has to be handed it.
enum class Stage : std::uint8_t {
    Layers,   // reading a page's layers, and widening them
    Compose,  // putting a picture together from them, its upscales in it
    Upload,   // the picture, and anything over it, to the display's textures
    Present,  // drawing them to the window, the swap in it
    Swap,     // SDL_RenderPresent alone: with vsync on, waiting for the display, so no cost
};
inline constexpr std::size_t kStages = 5;

struct StageTime {
    std::uint64_t calls = 0;
    double total_ms = 0.0;
    double peak_ms = 0.0;
};

// Where a run was seen, for the report: the renderer and sizes, empty without a window.
struct RunPlace {
    std::string display;
    std::size_t kept_bytes = 0;  // Enhanced's cache of upscaled parts
    std::size_t kept_parts = 0;
    std::size_t kept_peak_bytes = 0;
    std::array<std::size_t, 4> made{};  // parts upscaled: chunks, elements, bars, backdrops
    std::size_t made_ahead = 0;  // chunks made before the camera showed them
    std::size_t shown_ahead = 0;  // and of them, shown since
    std::size_t sprites_made_ahead = 0;  // sprite frames made before they were shown
    std::size_t sprites_shown_ahead = 0;
};

class FrameCounters {
public:
    void add(Stage stage, double ms);
    // A page done: its work since the last, every stage's but the swap's, and the upscaling in it.
    void end_page();
    void reset();
    const StageTime& stage(Stage stage) const { return stages_[static_cast<std::size_t>(stage)]; }
    std::size_t pages() const { return work_.size(); }
    // Lines of text, each starting "frame stats:".
    std::string report(const RunPlace& place) const;

private:
    std::array<StageTime, kStages> stages_{};
    std::array<double, kStages> at_last_page_{};
    double upscale_at_last_page_ = 0.0;
    unsigned long upscale_calls_at_last_page_ = 0;
    std::vector<float> work_;  // each page's, in ms
    double peak_page_upscale_ms_ = 0.0;
    unsigned long peak_page_upscale_calls_ = 0;
};

FrameCounters& frame_counters();

// The process's peak resident memory, in bytes.
std::size_t peak_memory_bytes();

// A stage timed for as long as it's in scope.
class Timed {
public:
    explicit Timed(Stage stage) : stage_(stage), start_(std::chrono::steady_clock::now()) {}
    ~Timed() { frame_counters().add(stage_, std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start_).count()); }
    Timed(const Timed&) = delete;
    Timed& operator=(const Timed&) = delete;

private:
    Stage stage_;
    std::chrono::steady_clock::time_point start_;
};

}  // namespace presentation
