// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include <doctest.h>

#include <algorithm>
#include <cstdint>
#include <map>
#include <string>
#include <vector>

#include "presentation/hd_text.hpp"
#include "presentation/layered.hpp"
#include "presentation/layered_draw.hpp"
#include "presentation/menu/menu.hpp"
#include "presentation/menu/menu_draw.hpp"
#include "presentation/tally_text.hpp"

using namespace presentation;

namespace {

std::string bundled(const char* file) { return find_font("", file); }

}  // namespace

TEST_CASE("hd text: a bundled face loads, and a missing one says so") {
    HdText font;
    CHECK_FALSE(font.ok());
    CHECK_FALSE(font.load("/nonexistent/Missing.ttf"));
    CHECK_FALSE(font.ok());
    const std::string path = bundled("Goldman-Bold.ttf");
    REQUIRE_MESSAGE(!path.empty(), "the bundled face isn't beside the tests");
    CHECK(font.load(path));
    CHECK(font.ok());
}

TEST_CASE("hd text: a capital is the size asked for, and text measures by its letters") {
    HdText font;
    const std::string path = bundled("Goldman-Bold.ttf");
    REQUIRE_MESSAGE(!path.empty(), "the bundled face isn't beside the tests");
    REQUIRE(font.load(path));
    const int one = font.measure("A", 20);
    const int two = font.measure("AA", 20);
    const int tall = font.measure("A", 40);
    CHECK(one > 0);
    CHECK(two > one);
    CHECK(tall > one);
    CHECK(font.measure("", 20) == 0);
}

TEST_CASE("hd text: the fill runs from the top colour to the bottom, in our pixels") {
    HdText font;
    const std::string path = bundled("Goldman-Bold.ttf");
    REQUIRE_MESSAGE(!path.empty(), "the bundled face isn't beside the tests");
    REQUIRE(font.load(path));
    Canvas canvas(64, 32, 2);
    canvas.fill(0);
    TextStyle style{0xffff0000, 0xffff0000, 0xff0000ff, 0.5f, 0x00000000, 0, 0, 0, 0xffffffff};
    font.draw(canvas, 4, 26 * canvas.scale, "I", style, 20 * canvas.scale, 0);

    int high = canvas.pixel_height(), low = -1;
    int high_red = 0, low_blue = 0;
    for (int y = 0; y < canvas.pixel_height(); ++y) {
        for (int x = 0; x < canvas.pixel_width(); ++x) {
            const std::uint32_t pixel = canvas.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(canvas.pixel_width()) + static_cast<std::size_t>(x)];
            if (((pixel >> 24) & 0xffu) < 128u) continue;
            if (y < high) {
                high = y;
                high_red = static_cast<int>((pixel >> 16) & 0xffu);
            }
            if (y > low) {
                low = y;
                low_blue = static_cast<int>(pixel & 0xffu);
            }
        }
    }
    REQUIRE(high <= low);
    CHECK(high_red > 128);
    CHECK(low_blue > 128);
}

TEST_CASE("hd text: a scaled canvas keeps a bar's pixels whole") {
    Canvas canvas(8, 8, 3);
    canvas.fill(0);
    canvas.bar(1, 2, 2, 1, 0xff123456);
    CHECK(canvas.pixels.size() == 24u * 24u);
    CHECK(canvas.pixels[(2 * 3) * 24 + (1 * 3)] == 0xff123456);
    CHECK(canvas.pixels[(2 * 3 + 2) * 24 + (1 * 3 + 2)] == 0xff123456);
    CHECK(canvas.pixels[(2 * 3 + 3) * 24 + (1 * 3)] == 0);
}

TEST_CASE("hd text: the bitmap face is still a Classic canvas of the page's size") {
    MenuCanvas canvas;
    CHECK(canvas.width == MenuCanvas::kWidth);
    CHECK(canvas.height == MenuCanvas::kHeight);
    CHECK(canvas.scale == 1);
    CHECK(canvas.pixels.size() == static_cast<std::size_t>(MenuCanvas::kWidth) * MenuCanvas::kHeight);

    std::vector<std::uint8_t> fonts(0x30, 0);
    fonts[5] = 0x80;          // plane 0, row 5, first column
    fonts[2 * 12 + 5] = 0x80;  // plane 2 too: the font's value 5
    TextFace face;
    face.fonts = &fonts;
    face.draw(canvas, 10, 10, "0", text_style::kMenu);
    CHECK(canvas.pixels[static_cast<std::size_t>(10 + 5) * MenuCanvas::kWidth + 10] != 0);
}

namespace {

class HeldValues : public MenuValues {
public:
    std::map<std::string, std::string> held;
    std::string get(const std::string& key) override { return held[key]; }
    void set(const std::string& key, const std::string& value) override { held[key] = value; }
    bool set_binding(const std::string& key, std::size_t slot, const std::string& name) override {
        held[key] = std::to_string(slot) + name;
        return true;
    }
};

Menu one_row_menu() {
    static HeldValues values;
    static const MenuModel model = [] {
        MenuModel made;
        MenuItem row;
        row.type = ItemType::Action;
        row.label = "A";
        made["m"] = MenuScreen{"M", {row}};
        return made;
    }();
    Menu menu(model, values);
    menu.open("m");
    return menu;
}

}  // namespace

TEST_CASE("hd text: a wide picture keeps the menu over the game's own 320 in its middle") {
    std::vector<std::uint8_t> fonts(0x30 * 41, 0);  // a cell filled everywhere, for seeing where it goes
    MenuText text;
    text.body.fonts = &fonts;
    text.header = text.body;

    Menu menu = one_row_menu();
    Canvas canvas(400, 200, 1);
    canvas.fill(0);
    draw_menu(canvas, text, menu, 40);

    const std::uint32_t background = canvas.pixels[0];  // the menu's dimming
    for (int y = 0; y < canvas.height; ++y) {
        for (int x = 0; x < canvas.width; ++x) {
            const std::uint32_t pixel = canvas.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(canvas.width) + static_cast<std::size_t>(x)];
            if (x < 40 || x >= 360) CHECK(pixel == background);
        }
    }
    // Olduvai's slab: 212 wide in the middle of the game's 320, which is the picture's middle; one row's height in the middle of 200.
    const auto at = [&](int x, int y) { return canvas.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(canvas.width) + static_cast<std::size_t>(x)]; };
    constexpr std::uint32_t kSlab = 0xe010141b;
    CHECK(at(40 + 54, 75) == kSlab);
    CHECK(at(40 + 54 + 211, 75 + 48) == kSlab);
    CHECK(at(40 + 53, 75) == background);
    CHECK(at(40 + 54, 74) == background);
    // The bone points at the chosen row, left of its label.
    CHECK(at(40 + 54 + 14, 108) != kSlab);
}

TEST_CASE("hd text: the menu dims the page only when asked, as on the title it doesn't") {
    std::vector<std::uint8_t> fonts(0x30 * 41, 0);
    MenuText text;
    text.body.fonts = &fonts;
    text.header = text.body;
    Menu menu = one_row_menu();
    Canvas canvas(320, 200, 1);
    draw_menu(canvas, text, menu, 0, false);
    CHECK(canvas.pixels[0] == 0u);
    draw_menu(canvas, text, menu, 0, true);
    CHECK((canvas.pixels[0] >> 24) != 0u);
}

TEST_CASE("hd text: a scaled picture's overlay is its game pixels times its scale") {
    MenuCanvas canvas(400, 200, 3);
    CHECK(canvas.pixel_width() == 1200);
    CHECK(canvas.pixel_height() == 600);
    CHECK(canvas.pixels.size() == 1200u * 600u);
    const Overlay overlay = overlay_of(canvas);
    CHECK(overlay.width == 400);
    CHECK(overlay.height == 200);
    CHECK(overlay.scale == 3);
    CHECK_FALSE(overlay.empty());
}

TEST_CASE("hd text: an HD face measures at the scale and draws inside its width") {
    HdText font;
    const std::string path = bundled("Goldman-Bold.ttf");
    REQUIRE_MESSAGE(!path.empty(), "the bundled face isn't beside the tests");
    REQUIRE(font.load(path));

    TextFace face;
    face.hd = &font;
    face.scale = 3;
    face.cap_px = 10 * face.scale;
    face.top_px = 1 * face.scale;
    CHECK(face.hd_ready());
    const int in_game_pixels = face.width_of("MENU");
    CHECK(in_game_pixels == (font.measure("MENU", face.cap_px) + face.scale - 1) / face.scale);

    Canvas canvas(320, 200, face.scale);
    canvas.fill(0);
    face.draw(canvas, 16, 16, "MENU", text_style::kMenu);
    int right = 0;
    for (int y = 0; y < canvas.pixel_height(); ++y) {
        for (int x = 0; x < canvas.pixel_width(); ++x) {
            if (canvas.pixels[static_cast<std::size_t>(y) * static_cast<std::size_t>(canvas.pixel_width()) + static_cast<std::size_t>(x)] != 0) right = x;
        }
    }
    CHECK(right <= (16 + in_game_pixels) * face.scale);
}

// -- The status bar's own, as a LayeredPicture composes it. --

namespace status_test {

constexpr int kScale = 4;
constexpr std::uint32_t kGold = 0xffe0c020;   // the palette's 7, the digits' gold, as the game's glyphs use it
constexpr std::uint32_t kWhite = 0xfffcfcfc;  // its 15, the labels' white
constexpr std::uint32_t kBar = 0xffa08080;    // its 14, the bar's own background

// A page whose view rows aren't the bar's business, its bar one index everywhere, and its last row (row 199) another.
core::IndexedFrame page_of(std::uint8_t bar, std::uint8_t last) {
    core::IndexedFrame frame;
    std::fill(frame.pixels.begin(), frame.pixels.end(), bar);
    for (int y = 0; y < systems::kViewHeight; ++y) {
        std::fill(frame.pixels.begin() + static_cast<std::ptrdiff_t>(y) * core::IndexedFrame::kWidth,
                  frame.pixels.begin() + static_cast<std::ptrdiff_t>(y + 1) * core::IndexedFrame::kWidth, 1);
    }
    std::fill(frame.pixels.begin() + static_cast<std::ptrdiff_t>(199) * core::IndexedFrame::kWidth,
              frame.pixels.begin() + static_cast<std::ptrdiff_t>(200) * core::IndexedFrame::kWidth, last);
    return frame;
}

// The level's 16, in the roles the bar's glyphs give them: 0 black, 1 grey (the view's), 2 the digits' light and 7 their gold, 6 the
// glyphs' edge, 9 green (row 199's), 13 the shade, 14 the bar's brown-grey, 15 the labels' white.
std::vector<std::uint8_t> palette() {
    std::vector<std::uint8_t> p(16 * 3, 0);
    const auto set = [&](int i, std::uint8_t r, std::uint8_t g, std::uint8_t b) {
        p[static_cast<std::size_t>(i) * 3] = r, p[static_cast<std::size_t>(i) * 3 + 1] = g, p[static_cast<std::size_t>(i) * 3 + 2] = b;
    };
    set(1, 30, 30, 30);
    set(2, 60, 56, 28);
    set(6, 4, 4, 4);
    set(7, 56, 48, 8);
    set(9, 10, 60, 20);
    set(13, 28, 24, 22);
    set(14, 40, 32, 32);
    set(15, 63, 63, 63);
    return p;
}

std::uint32_t pixel_at(const Picture& picture, int x, int y) {
    const std::size_t at = (static_cast<std::size_t>(y) * static_cast<std::size_t>(picture.width) + static_cast<std::size_t>(x)) * 4;
    return 0xff000000u | static_cast<std::uint32_t>(picture.rgba[at]) << 16 | static_cast<std::uint32_t>(picture.rgba[at + 1]) << 8 | picture.rgba[at + 2];
}

systems::SceneLayers layers_of(std::uint8_t bar, core::StatusShown values = {}) {
    systems::SceneLayers layers;  // no tiles, shadows or drawn parts: the view's own composition isn't this test's
    layers.status.assign(std::size_t{320} * 23, bar);
    layers.status_values = values;
    return layers;
}

bool gold_in(const Picture& picture, int x0, int x1, int y0, int y1) {
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            if (pixel_at(picture, x, y) == kGold) return true;
        }
    }
    return false;
}

bool white_in(const Picture& picture, int x0, int x1, int y0, int y1) {
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            if (pixel_at(picture, x, y) == kWhite) return true;
        }
    }
    return false;
}

}  // namespace status_test

TEST_CASE("hd text: the face composes the status bar over the panel, keeping the page's pictures") {
    using namespace status_test;
    core::IndexedFrame page = page_of(14, 9);
    const std::vector<std::uint8_t> colours = palette();
    HdText face;
    const std::string path = bundled("Goldman-Bold.ttf");
    REQUIRE_MESSAGE(!path.empty(), "the bundled face isn't beside the tests");
    REQUIRE(face.load(path));

    systems::SceneLayers layers = layers_of(14, core::StatusShown{9, 12345, 2, 0x1f, {0, 1, 2, 3, 4, 5, 0}});
    // Old ink where the face composes, and the page's pictures where it doesn't.
    constexpr std::uint8_t kOld = 5;
    const auto put = [&](int x, int y, std::uint8_t index) {
        layers.status[static_cast<std::size_t>(y) * 320 + static_cast<std::size_t>(x)] = index;
    };
    put(60, 3, kOld);    // beside LIVES:, where the panel's old word ran on
    put(64, 15, kOld);   // beside the lives' cell
    put(194, 15, kOld);  // past the score's cells
    put(203, 3, kOld);   // before ENERGY:
    put(10, 15, kOld);   // the face
    put(210, 15, kOld);  // a heart
    put(270, 15, kOld);  // the bonus corner

    PictureStyle style;
    style.enhanced = true;
    style.profile = "retro";
    style.scale = kScale;

    LayeredPicture picture;
    const auto& canvas = picture.compose(layers, page, colours, style, placed(layers, kScale), StatusHud{&face, kScale});
    CHECK(canvas.width == 320 * kScale);
    CHECK(canvas.height == (systems::kViewHeight + 24) * kScale);

    const int kBarTop = systems::kViewHeight * kScale;
    const auto at = [&](int x, int y) { return pixel_at(canvas, x * kScale, kBarTop + y * kScale); };
    // What the face composes is the panel's own background, with none of the old glyphs left under it.
    CHECK(at(60, 3) == kBar);
    CHECK(at(64, 15) == kBar);
    CHECK(at(194, 15) == kBar);
    CHECK(at(203, 3) == kBar);
    // The face, the hearts and the bonus corner keep the page's pixels.
    CHECK(at(10, 15) == 0xff000000);   // index 5
    CHECK(at(210, 15) == 0xff000000);
    CHECK(at(270, 15) == 0xff000000);
    // The words and values are the face's, where the game's glyphs have their ink and in their colours: the labels white, the lives'
    // digit and every score cell gold.
    CHECK(white_in(canvas, 25 * kScale, 50 * kScale, kBarTop + 3 * kScale, kBarTop + 7 * kScale));
    CHECK(white_in(canvas, 113 * kScale, 141 * kScale, kBarTop + 3 * kScale, kBarTop + 7 * kScale));
    CHECK(white_in(canvas, 206 * kScale, 238 * kScale, kBarTop + 3 * kScale, kBarTop + 7 * kScale));
    CHECK(white_in(canvas, 27 * kScale, 34 * kScale, kBarTop + 12 * kScale, kBarTop + 19 * kScale));  // the X
    CHECK(gold_in(canvas, 41 * kScale, 53 * kScale, kBarTop + 10 * kScale, kBarTop + 19 * kScale));
    for (int cell = 0; cell < 7; ++cell) {
        const int left = 72 + cell * 16;
        CHECK(gold_in(canvas, left * kScale, (left + 16) * kScale, kBarTop + 10 * kScale, kBarTop + 19 * kScale));
    }
    CHECK(pixel_at(canvas, 3 * kScale, 199 * kScale) == 0xff28f050);  // the page's last row, from the page and not the strip
}

TEST_CASE("hd text: hud off, the status bar stays the page's own, four times it") {
    using namespace status_test;
    core::IndexedFrame page = page_of(14, 9);
    const std::vector<std::uint8_t> colours = palette();
    PictureStyle style;
    style.enhanced = true;
    style.profile = "retro";
    style.scale = kScale;
    systems::SceneLayers layers = layers_of(14);

    LayeredPicture picture;
    const auto& canvas = picture.compose(layers, page, colours, style);
    const int kBarTop = systems::kViewHeight * kScale;
    const std::size_t kStride = core::IndexedFrame::kWidth;
    bool same = true;
    for (int y = kBarTop; y < canvas.height; ++y) {
        for (int x = 0; x < 320 * kScale; x += kScale * 4) {
            const int px = x / kScale, py = y / kScale - systems::kViewHeight;
            const std::uint8_t index = page.pixels[static_cast<std::size_t>(systems::kViewHeight + py) * kStride + static_cast<std::size_t>(px)];
            const std::uint32_t want = 0xff000000u | static_cast<std::uint32_t>(colours[index * 3] * 4) << 16 |
                                       static_cast<std::uint32_t>(colours[index * 3 + 1] * 4) << 8 | static_cast<std::uint32_t>(colours[index * 3 + 2] * 4);
            if (pixel_at(canvas, x, y) != want) same = false;
        }
    }
    CHECK(same);
    CHECK_FALSE(gold_in(canvas, 0, canvas.width, kBarTop, canvas.height));
}

TEST_CASE("hd text: widescreen's side gaps take the status bar's own colour") {
    using namespace status_test;
    core::IndexedFrame page = page_of(14, 9);
    const std::vector<std::uint8_t> colours = palette();
    PictureStyle style;
    style.enhanced = true;
    style.profile = "retro";
    style.scale = kScale;
    systems::SceneLayers layers = layers_of(14);
    layers.wide = 400;

    LayeredPicture picture;
    const auto& canvas = picture.compose(layers, page, colours, style);
    CHECK(canvas.width == 400 * kScale);
    CHECK(canvas.height == (systems::kViewHeight + 24) * kScale);

    // The bar spans `status_left` and on by its 320's own width; either side the bar's edge columns run on, row for row.
    const int kStatusLeft = (400 - 320) * kScale / 2;
    const int kBarTop = systems::kViewHeight * kScale;
    REQUIRE(pixel_at(canvas, kStatusLeft, kBarTop + 5) != 0xff000000u);  // the bar's colour isn't the black the gaps used to be
    for (int y = kBarTop; y < canvas.height; ++y) {
        const std::uint32_t left = pixel_at(canvas, kStatusLeft, y), right = pixel_at(canvas, kStatusLeft + 320 * kScale - 1, y);
        CHECK(pixel_at(canvas, 0, y) == left);
        CHECK(pixel_at(canvas, kStatusLeft - 1, y) == left);
        CHECK(pixel_at(canvas, kStatusLeft + 320 * kScale, y) == right);
        CHECK(pixel_at(canvas, canvas.width - 1, y) == right);
    }
    // Above the bar, the widescreen does what it did: the view's spare rows stay black.
    CHECK(pixel_at(canvas, 0, kBarTop - 1) == 0xff000000u);
    CHECK(pixel_at(canvas, canvas.width - 1, kBarTop - 1) == 0xff000000u);
}


TEST_CASE("hd text: a fitted glyph is rasterised once and drawn again the same, and the bar's are all made with its first picture") {
    using namespace status_test;
    HdText face;
    REQUIRE(face.load(bundled("Goldman-Bold.ttf")));
    const TextStyle style{0xffffffffu, 0xffc0c0c0u, 0xff808080u, 0.5f, 0xff000000u, 0xff202020u, 1, 1, 0xffc0c0c0u};
    Canvas first{40, 20, 3};
    Canvas again{40, 20, 3};
    face.draw_fitted(first, {6, 6, 90, 36}, "SCORE:", style, 3);
    const std::size_t kept = face.fitted_kept();
    CHECK(kept > 0);
    face.draw_fitted(again, {6, 6, 90, 36}, "SCORE:", style, 3);
    CHECK(face.fitted_kept() == kept);
    CHECK(first.pixels == again.pixels);

    HdText bar;
    REQUIRE(bar.load(bundled("Goldman-Bold.ttf")));
    const core::IndexedFrame page = page_of(14, 9);
    PictureStyle picture_style;
    picture_style.enhanced = true;
    picture_style.profile = "retro";
    picture_style.scale = kScale;
    const systems::SceneLayers low = layers_of(14, core::StatusShown{1, 120, 2, 0x1f, {0, 0, 0, 1, 2, 0, 0}});
    LayeredPicture picture;
    picture.compose(low, page, palette(), picture_style, placed(low, kScale), StatusHud{&bar, kScale});
    const std::size_t readied = bar.fitted_kept();
    const systems::SceneLayers high = layers_of(14, core::StatusShown{9, 987654, 2, 0x1f, {9, 8, 7, 6, 5, 4, 0}});
    picture.compose(high, page, palette(), picture_style, placed(high, kScale), StatusHud{&bar, kScale});
    CHECK(bar.fitted_kept() == readied);
}

TEST_CASE("hd text: the summary's glyphs drawn on a window round them are the whole picture's, and a draw past it is counted") {
    HdText face;
    REQUIRE(face.load(bundled("Goldman-Bold.ttf")));
    constexpr int kAt = 2;
    Picture page;
    page.width = core::IndexedFrame::kWidth * kAt;
    page.height = core::IndexedFrame::kHeight * kAt;
    page.rgba.resize(static_cast<std::size_t>(page.width) * static_cast<std::size_t>(page.height) * 4);
    for (std::size_t i = 0; i < page.rgba.size(); ++i) page.rgba[i] = static_cast<std::uint8_t>((i * 37) % 251);
    TextStyle shaded = text_style::kTally;
    const std::vector<TallyGlyph> glyphs{{0, 0, 8, 10, '0', shaded}, {150, 20, 8, 10, '7', shaded}, {311, 189, 9, 11, '%', shaded}};
    const TallyLook look{true, true, false};
    Picture windowed = page;
    draw_tally_glyphs(windowed, kAt, glyphs, face, look);
    Canvas whole = canvas_of(page, core::IndexedFrame::kWidth, core::IndexedFrame::kHeight, kAt);
    for (const TallyGlyph& g : glyphs) face.draw_fitted(whole, {g.left * kAt, g.top * kAt, g.width * kAt, g.height * kAt}, std::string(1, g.says), g.style, kAt);
    Picture expected = page;
    picture_of(whole, expected);
    CHECK(windowed.rgba == expected.rgba);
    CHECK(windowed.rgba != page.rgba);

    Canvas window = canvas_window(page, 10, 10, 20, 20, kAt);
    const std::vector<std::uint32_t> before = window.pixels;
    face.draw_fitted(window, {100 * kAt, 100 * kAt, 8 * kAt, 10 * kAt}, "8", shaded, kAt);
    CHECK(window.missed > 0);
    CHECK(window.pixels == before);
}
