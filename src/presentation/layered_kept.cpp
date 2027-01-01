// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include <algorithm>
#include <utility>
#include <vector>

#include "presentation/layered.hpp"

namespace presentation {
namespace {

// A map entry's bytes past its value: the tree's three links and its colour, as the usual libraries lay a node out.
constexpr std::size_t kNodeBytes = 4 * sizeof(void*);

}  // namespace

std::size_t LayeredPicture::chunk_bytes(const Chunk& chunk) {
    return chunk.picture.rgba.size() + chunk.runs.size() * sizeof(Run) + chunk.row_runs.size() * sizeof(std::size_t) + sizeof(std::pair<const ChunkKey, Chunk>) + kNodeBytes;
}

std::size_t LayeredPicture::element_bytes(const Element& element) {
    return element.picture.rgba.size() + sizeof(std::pair<const systems::LayerImage* const, Element>) + kNodeBytes;
}

std::size_t LayeredPicture::held() const { return kept_bytes_ + canvas_.rgba.capacity() + status_.rgba.capacity() + backdrop_.rgba.capacity(); }

void LayeredPicture::forget_if_changed(const std::vector<std::uint8_t>& palette, const PictureStyle& style) {
    ++turn_;
    if (palette == palette_ && style == style_) {
        if (held() > most_kept_bytes_) forget_oldest();
        return;
    }
    ++generation_;
    chunks_.clear();
    elements_.clear();
    banners_.clear();
    drawn_.whole = false;  // its parts are gone
    kept_bytes_ = 0;
    status_key_ = 0;
    backdrop_from_ = nullptr;
    palette_ = palette;
    style_ = style;
}

// Past the budget, the parts longest unplaced go, until a quarter of it is free with the canvas, the bar and the backdrop counted:
// not the last picture's, which the canvas is still known by. What's forgotten is made again the same if it's wanted, so no picture
// changes.
void LayeredPicture::forget_oldest() {
    struct Old {
        std::uint64_t used;
        bool chunk;
        ChunkKey key;
        const systems::LayerImage* image;
    };
    std::vector<Old> old;
    for (const auto& [key, chunk] : chunks_) {
        if (chunk.used + 1 < turn_) old.push_back({chunk.used, true, key, nullptr});
    }
    for (const auto& [image, element] : elements_) {
        if (element.used + 1 < turn_) old.push_back({element.used, false, 0, image});
    }
    std::sort(old.begin(), old.end(), [](const Old& a, const Old& b) { return a.used < b.used; });
    const std::size_t fixed = held() - kept_bytes_;
    const std::size_t enough = most_kept_bytes_ - most_kept_bytes_ / 4;
    const std::size_t parts = enough > fixed ? enough - fixed : 0;
    for (const Old& o : old) {
        if (kept_bytes_ <= parts) break;
        if (o.chunk) {
            const auto at = chunks_.find(o.key);
            kept_bytes_ -= chunk_bytes(at->second);
            chunks_.erase(at);
        } else {
            const auto at = elements_.find(o.image);
            kept_bytes_ -= element_bytes(at->second);
            elements_.erase(at);
        }
    }
}

void LayeredPicture::count_kept(std::size_t bytes) {
    kept_bytes_ += bytes;
    peak_kept_bytes_ = std::max(peak_kept_bytes_, held());
}

LayeredPicture::Kept LayeredPicture::kept() const {
    return {chunks_.size() + elements_.size() + banners_.size(), held(), std::max(peak_kept_bytes_, held()), made_, made_ahead_, shown_ahead_, sprites_made_ahead_, sprites_shown_ahead_};
}

}  // namespace presentation
