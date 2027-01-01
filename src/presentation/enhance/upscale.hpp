// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
// One-call upscale for Enhanced, from Olduvai's enhance/: every picture goes through it.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace enhance {

// The hd_profile names, in menu order.  "native" is accepted (identity; HD off upstream).
const std::vector<std::string>& supported_hd_profiles();

// True iff `profile` is one of supported_hd_profiles().
bool is_supported_hd_profile(const std::string& profile);

// The profile's scaler copies whole source pixels (palette and binary alpha
// kept), so sprite transparency is re-stamped as a nearest upscale of the
// source mask.  False for blending scalers (omniscale), whose
// anti-aliased edge is kept.  Every scaler must be classified here: a missing
// palette-preserving one leaves a partial-alpha halo that no gameplay trace
// catches.  Unknown profile: false.
bool profile_preserves_palette(const std::string& profile);

// What upscale_rgba actually runs for this profile and scale, in words
// ("Scale3x (MMPX has no 3x form)", "MMPX, two passes"): the profile names
// describe a look, and at x3 three of them are the same scaler.
std::string describe_hd_scaler(const std::string& profile, int scale);

// The render scales the table runs: 2 to kMaxHdScale.  max_hd_scale() is the
// largest a profile has a real scaler for: 6 for xBRF and OmniScale (scalers
// that take the factor), 4 for the rest (2x-based: chaining past x4
// compounds artefacts).
inline constexpr int kMaxHdScale = 6;
int max_hd_scale(const std::string& profile);

// The Options menu's name for a profile ("Off", "Scale2x/3x", "MMPX"); empty
// for an unknown one.
std::string hd_profile_label(const std::string& profile);

// RGBA w x h in, (w*scale) x (h*scale) out.  Each profile reaches each factor
// by the route its entry in upscale.cpp's table gives (the scaler itself, its 2x
// twice, Scale3x where it has no 3x form, or replication); describe_hd_scaler()
// words that same entry.
// scale 1 returns the input.  An unknown profile throws std::invalid_argument;
// validate with is_supported_hd_profile() at startup.
std::vector<std::uint8_t> upscale_rgba(const std::vector<std::uint8_t>& px,
                                       int w, int h, int scale,
                                       const std::string& profile);

// Wall time inside upscale_rgba since the last reset, for the timedemo's report.
struct UpscaleStats {
    double ms = 0.0;
    unsigned long calls = 0;
};
UpscaleStats upscale_stats();
void reset_upscale_stats();


}  // namespace enhance
