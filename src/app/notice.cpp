// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "app/notice.hpp"

#include <SDL.h>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <sstream>

#include "app/bug_report.hpp"
#include "app/play_fonts.hpp"
#include "presentation/canvas.hpp"
#include "presentation/picture.hpp"

namespace app {
namespace {

constexpr std::uint32_t kGround = 0xff121018;
constexpr std::uint32_t kGold = 0xffffc440;
constexpr std::uint32_t kGrey = 0xffdcdce4;
constexpr Uint32 kDeafMs = 700;  // the button that launched the port may still be down
constexpr Uint32 kLongestMs = 120000;
constexpr int kShotWidth = 1024, kShotHeight = 600;

presentation::TextStyle flat(std::uint32_t colour) { return presentation::TextStyle{colour, colour, colour, 0.5f, 0, 0, 0, 0, colour}; }

// The face draws bytes: what isn't ASCII shows as '?', so a path keeps its length and shape.
std::string ascii(const std::string& text) {
    std::string out;
    for (std::size_t i = 0; i < text.size(); ++i) {
        const auto c = static_cast<unsigned char>(text[i]);
        if (c < 0x80) {
            out += text[i];
        } else if ((c & 0xc0) == 0xc0) {
            out += '?';  // a character's first byte; the rest of it are skipped
        }
    }
    return out;
}

// Olduvai's layout: a capital a 34th of the height, the longest line fitted to 90% of the width and the block to 90% of the
// height, never under 8 pixels; two capitals a line.
presentation::Canvas painted(const PlayFonts& fonts, const std::vector<std::string>& lines, int width, int height) {
    presentation::Canvas canvas(width, height, 1);
    std::fill(canvas.pixels.begin(), canvas.pixels.end(), kGround);
    constexpr int kSmallest = 8;
    int cap = std::max(kSmallest, height / 34);
    int widest = 1;
    for (const std::string& line : lines) widest = std::max(widest, fonts.body.measure(ascii(line), cap));
    if (widest > width * 9 / 10) cap = std::max(kSmallest, cap * (width * 9 / 10) / widest);
    const int tall = static_cast<int>(lines.size()) * cap * 2;
    if (tall > height * 9 / 10) cap = std::max(kSmallest, cap * (height * 9 / 10) / tall);
    int baseline = (height - static_cast<int>(lines.size()) * cap * 2) / 2 + cap * 3 / 2;
    for (std::size_t i = 0; i < lines.size(); ++i, baseline += cap * 2) {
        const presentation::HdText& face = i == 0 ? fonts.display : fonts.body;
        const std::string line = ascii(lines[i]);
        face.draw(canvas, (width - face.measure(line, cap)) / 2, baseline, line, flat(i == 0 ? kGold : kGrey), cap);
    }
    return canvas;
}

bool write_shot(const std::string& path, const presentation::Canvas& canvas) {
    presentation::Picture picture;
    picture.width = canvas.width;
    picture.height = canvas.height;
    picture.rgba.reserve(canvas.pixels.size() * 4);
    for (const std::uint32_t pixel : canvas.pixels) {
        picture.rgba.push_back(static_cast<std::uint8_t>(pixel >> 16));
        picture.rgba.push_back(static_cast<std::uint8_t>(pixel >> 8));
        picture.rgba.push_back(static_cast<std::uint8_t>(pixel));
        picture.rgba.push_back(0xff);
    }
    return write_png_rgba(path, picture);
}

bool answered(const SDL_Event& event, Uint32 since) {
    if (event.type == SDL_QUIT) return true;
    const bool input = event.type == SDL_KEYDOWN || event.type == SDL_JOYBUTTONDOWN || event.type == SDL_CONTROLLERBUTTONDOWN ||
                       event.type == SDL_MOUSEBUTTONDOWN || event.type == SDL_FINGERDOWN;
    return input && SDL_GetTicks() - since > kDeafMs;
}

// Until any button, or the longest wait. Every pad is opened: a handheld has no keyboard.
void wait_for_any_button(SDL_Renderer* renderer, SDL_Texture* texture) {
    std::vector<SDL_Joystick*> pads;
    for (int i = 0; i < SDL_NumJoysticks(); ++i) {
        // A const pointee couldn't go into `pads`, which SDL_JoystickClose takes from.
        if (SDL_Joystick* pad = SDL_JoystickOpen(i); pad != nullptr) pads.push_back(pad);  // NOLINT(misc-const-correctness)
    }
    const Uint32 began = SDL_GetTicks();
    for (bool done = false; !done && SDL_GetTicks() - began < kLongestMs;) {
        SDL_RenderCopy(renderer, texture, nullptr, nullptr);
        SDL_RenderPresent(renderer);
        SDL_Event event;
        while (!done && SDL_WaitEventTimeout(&event, 100) != 0) done = answered(event, began);
    }
    for (SDL_Joystick* pad : pads) SDL_JoystickClose(pad);
}

}  // namespace

std::vector<std::string> wrapped(const std::string& text, std::size_t width) {
    std::vector<std::string> lines;
    std::istringstream paragraphs(text);
    for (std::string paragraph; std::getline(paragraphs, paragraph);) {
        std::istringstream words(paragraph);
        std::string line;
        for (std::string word; words >> word;) {
            if (!line.empty() && line.size() + 1 + word.size() > width) {
                lines.push_back(line);
                line.clear();
            }
            line += (line.empty() ? "" : " ") + word;
        }
        lines.push_back(line);
    }
    return lines;
}

bool show_text_screen(const std::vector<std::string>& lines) {
    PlayFonts fonts;
    fonts.load();
    if (!fonts.body.ok() || !fonts.display.ok()) return false;
    if (const char* shot = std::getenv("LAETOLI_NOFILES_SHOT")) return write_shot(shot, painted(fonts, lines, kShotWidth, kShotHeight));
    if (SDL_InitSubSystem(SDL_INIT_VIDEO | SDL_INIT_JOYSTICK) != 0) return false;
    bool shown = false;
    SDL_Window* window = SDL_CreateWindow("Laetoli", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED, 1280, 720, SDL_WINDOW_FULLSCREEN_DESKTOP);
    // Vsync: on KMSDRM a present without it is an asynchronous flip, which the A12's driver refuses (Olduvai's finding).
    SDL_Renderer* renderer = window != nullptr ? SDL_CreateRenderer(window, -1, SDL_RENDERER_PRESENTVSYNC) : nullptr;
    if (window != nullptr && renderer == nullptr) renderer = SDL_CreateRenderer(window, -1, 0);
    int width = 0, height = 0;
    if (renderer != nullptr && SDL_GetRendererOutputSize(renderer, &width, &height) == 0 && width > 0 && height > 0) {
        const presentation::Canvas canvas = painted(fonts, lines, width, height);
        if (SDL_Texture* texture = SDL_CreateTexture(renderer, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STATIC, width, height)) {
            SDL_UpdateTexture(texture, nullptr, canvas.pixels.data(), width * static_cast<int>(sizeof(std::uint32_t)));
            wait_for_any_button(renderer, texture);
            SDL_DestroyTexture(texture);
            shown = true;
        }
    }
    if (renderer != nullptr) SDL_DestroyRenderer(renderer);
    if (window != nullptr) SDL_DestroyWindow(window);
    SDL_QuitSubSystem(SDL_INIT_VIDEO | SDL_INIT_JOYSTICK);
    return shown;
}

}  // namespace app
