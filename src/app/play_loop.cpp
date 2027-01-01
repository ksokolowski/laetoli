// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include "app/play_loop.hpp"

#include <algorithm>
#include <array>
#include <utility>

#include "app/menu_orders.hpp"
#include "core/places.hpp"
#include "core/word.hpp"
#include "core/timer.hpp"
#include "presentation/input/action_map.hpp"
#include "systems/boss.hpp"
#include "systems/entities.hpp"
#include "systems/warps.hpp"
#include "systems/keyboard.hpp"

namespace app {
namespace {

constexpr double kMenuPassSeconds = 1.0 / 70.0;
constexpr int kHintX = 244, kHintY = 2;
constexpr std::uint32_t kNoteSteps = 90;  // about a second and a half
constexpr std::uint8_t kMenuKey = 0x01;  // key_quit's code: cs:1850 leaves the program, and here a menu asks first

// On Olduvai's model, off unless asked for. A level's change waits for the frame's end.
struct Pass {
    Session& game;
    const PlayHooks& hooks;
    KeyLog& log;
    std::uint32_t step = 0;
    int change_level = 0;
    MenuOrders orders{};
    bool show_secrets = false;
    bool show_warps = false;
    const char* note = nullptr;  // what was last told, until note_until
    std::uint32_t note_until = 0;
    bool leaving = false;
    bool in_a_wait = false;  // the frame's own, which can't be left midway
    std::array<bool, 0x80> held{};
    GameMenu menu{hooks.menu};
    presentation::MenuCanvas canvas{};

    // The overlay takes the picture's own size and scale, so HD text keeps its detail and a wide picture isn't stretched.
    void match_canvas() {
        if (canvas.width != hooks.text.width || canvas.height != hooks.text.height || canvas.scale != hooks.text.scale) {
            canvas = presentation::MenuCanvas(hooks.text.width, hooks.text.height, hooks.text.scale);
        }
    }

    presentation::MenuText menu_text() const {
        const int scale = hooks.text.hd() ? hooks.text.scale : 1;
        presentation::MenuText text;
        text.body.fonts = &game.fonts();
        text.body.hd = hooks.text.hd() ? hooks.text.body : nullptr;
        text.body.scale = scale;
        text.body.cap_px = 13 * scale / 2;  // a capital of 6.5 in a row of 11: Goldman is wider than Olduvai's face, so smaller than its 8
        text.body.top_px = 2 * scale;
        text.header = text.body;
        if (hooks.text.hd() && hooks.text.display != nullptr && hooks.text.display->ok()) text.header.hd = hooks.text.display;
        return text;
    }

    void cheat(std::uint8_t code) {
        constexpr std::uint8_t kFullEnergy = 3;
        constexpr std::uint8_t kPlentyOfLives = 9;
        core::State& s = game.state();
        if (code == presentation::kCheatGod) s.cheat.god = s.cheat.spares() ? core::God::Off : core::God::NoDamage;
        if (code == presentation::kCheatRefill) {
            s.records.set_b(core::place::kEnergy, kFullEnergy);
            s.records.set_b(core::place::kLives, std::max(s.records.b(core::place::kLives), kPlentyOfLives));
        }
        if (code == presentation::kCheatNextLevel) change_level = 1;
        if (code == presentation::kCheatPreviousLevel) change_level = -1;
        if (code == presentation::kCheatBeatBoss) systems::beat_boss(s);
    }

    // A key to the game, kept. One the game saw no press of, as the menu had it, it doesn't see the release of either.
    bool to_game(std::uint8_t sent) {
        const std::uint8_t code = sent & static_cast<std::uint8_t>(~systems::kScanRelease);
        const bool pressed = (sent & systems::kScanRelease) == 0;
        if (!pressed && !held[code]) return true;
        held[code] = pressed;
        log.events.push_back({step, sent});
        return systems::key_event(game.state(), sent);
    }

    // What a menu did goes in the log as a key would, so a replay does it with no menu.
    void menu_did(std::uint8_t code) {
        log.events.push_back({step, code});
        key(code);
    }

    // Or they'd stick, held all through.
    void let_go_of_held_keys() {
        for (std::size_t code = 0; code < held.size(); ++code) {
            if (held[code]) to_game(static_cast<std::uint8_t>(code) | systems::kScanRelease);
        }
    }

    // False if the window closed.
    bool menu_passes() {
        while (menu.is_open()) {
            match_canvas();
            const int origin = (canvas.width - presentation::MenuCanvas::kWidth) / 2;
            if (const presentation::NoteEditor* editor = menu.editor()) presentation::draw_note_editor(canvas, menu_text(), *editor, origin);
            else presentation::draw_menu(canvas, menu_text(), menu.menu(), origin, in_a_wait || game.menu_place() != MenuPlace::Title);
            show(&canvas);
            hooks.wait(kMenuPassSeconds);
            std::vector<std::uint8_t> codes;
            if (!hooks.poll(codes, true)) return false;
            for (const std::uint8_t sent : codes) menu.key(static_cast<std::uint8_t>(sent & ~systems::kScanRelease), (sent & systems::kScanRelease) == 0);
            if (hooks.typed) menu.type(hooks.typed());
            if (hooks.pad_button) {
                const std::string button = hooks.pad_button(menu.wants_pad_button());
                if (!button.empty()) menu.pad_button(button);
            }
            menu.tick();
        }
        return true;
    }

    // The menu, until it closes, with the game standing still. Its passes aren't the game's, so they aren't logged and don't count.
    void run_menu(MenuOpening opening = MenuOpening::Usual) {
        let_go_of_held_keys();
        const bool in_level = !in_a_wait && game.menu_place() == MenuPlace::Level;
        menu.open(in_a_wait ? MenuPlace::OnlyExit : game.menu_place(), opening, log.cheats, game.cheats());
        if (!menu_passes() || menu.asked() == MenuAsked::Exit) {
            leaving = true;
            return;
        }
        for (const std::uint8_t order : orders_from(menu)) menu_did(order);
        if (!log.cheats || !in_level) return;
        show_secrets = menu.show_secrets();
        show_warps = menu.show_warps();
        for (const std::uint8_t order : cheat_orders_from(menu, game.cheats())) menu_did(order);
    }

    // One key. A cheat's key does nothing with cheats off, and a release of one does nothing at all.
    bool key(std::uint8_t sent) {
        const auto code = static_cast<std::uint8_t>(sent & ~systems::kScanRelease);
        const bool pressed = (sent & systems::kScanRelease) == 0;
        if (orders.expects_which() || MenuOrders::is_order(code)) {
            orders.take(sent);
            return true;
        }
        if (code == kMenuKey || code == presentation::kReport || code == presentation::kOpenCheats) {
            if (pressed) open_by_key(code);
            return !leaving;
        }
        if (code >= presentation::kCheatGod && code <= presentation::kCheatBeatBoss) {
            if (log.cheats && pressed) cheat(code);
            return true;
        }
        return to_game(sent);
    }

    void open_by_key(std::uint8_t code) {
        if (code == kMenuKey) run_menu();
        if (code == presentation::kReport) run_menu(MenuOpening::Report);
        if (code == presentation::kOpenCheats && log.cheats && !in_a_wait && game.menu_place() == MenuPlace::Level) run_menu(MenuOpening::Cheats);
    }

    // A mark on a cell of the player's level, pulsing between two colours. Nothing but this knows of it, so the game can't tell.
    struct Mark {
        const char* says;
        std::uint32_t colour;
        std::uint32_t dark;
    };
    void draw_marks(int origin_x, std::pair<int, int> view, const std::vector<std::uint16_t>& places, const Mark& as) {
        constexpr int kCellPixels = 16;
        constexpr std::uint32_t kWhite = 0xffffffff, kShade = 0xa0000000;
        constexpr std::uint32_t kPulsePages = 8;
        const presentation::MenuText text = menu_text();
        for (const std::uint16_t at : places) {
            const int x = origin_x + (at & 0xff) * kCellPixels - view.first;
            const int y = (at >> 8) * kCellPixels - view.second;
            const std::uint32_t colour = (step / kPulsePages) % 2 == 0 ? as.colour : kWhite;
            canvas.bar(x, y, kCellPixels, kCellPixels, colour);
            canvas.bar(x + 1, y + 1, kCellPixels - 2, kCellPixels - 2, kShade);
            presentation::TextStyle mark = presentation::text_style::kHint;
            mark.top = colour;
            mark.middle = colour;
            mark.bottom = as.dark;
            mark.flat = colour;
            text.body.draw(canvas, x + (kCellPixels - text.body.width_of(as.says)) / 2, y + (kCellPixels - presentation::kCharHeight) / 2, as.says, mark);
        }
    }
    // Hidden spots in gold with a question mark; where a warp is entered, by ducking, in blue with a V.
    void draw_secrets(int origin_x, std::pair<int, int> view) { draw_marks(origin_x, view, systems::hidden_spots(game.state()), {"?", 0xffffd860, 0xffb29200}); }
    void draw_warps(int origin_x, std::pair<int, int> view) { draw_marks(origin_x, view, systems::warp_entries(game.state()), {"V", 0xff60c8ff, 0xff2060b0}); }

    bool marks_shown() const { return (show_secrets || show_warps) && game.menu_place() == MenuPlace::Level; }
    // The world pixel at the top left of the game's view.
    std::pair<int, int> page_view() const {
        constexpr int kCellPixels = 16;
        const core::State& s = game.state();
        return {s.camera_col * kCellPixels, s.camera_row * kCellPixels + core::signed_byte(s.fine_y)};
    }
    OverAt follow() {
        if (!marks_shown()) return {};
        return [this](int view_x, int view_y) { return over_the_page({view_x, view_y}); };
    }
    void show(const presentation::MenuCanvas* over, OverAt at = {}) {
        if (hooks.follow) hooks.follow(std::move(at));
        hooks.show(over, step);
    }

    // The title's picture says nothing of the menu, as it's the original's, so this does.
    const presentation::MenuCanvas* over_the_page() { return over_the_page(page_view()); }
    const presentation::MenuCanvas* over_the_page(std::pair<int, int> view) {
        const bool hint = game.title() != nullptr && game.title()->at_title_wait();
        const bool secrets = show_secrets && game.menu_place() == MenuPlace::Level;
        const bool warps = show_warps && game.menu_place() == MenuPlace::Level;
        const bool told = note != nullptr && step < note_until;
        if (!hint && !secrets && !warps && !told) return nullptr;
        match_canvas();
        canvas.fill(0);
        // A wide picture keeps the game's 320-pixel view in the middle; the hint and the marks stay over it.
        const int origin = (canvas.width - presentation::MenuCanvas::kWidth) / 2;
        if (hint) {
            const presentation::MenuText text = menu_text();
            text.body.draw(canvas, origin + kHintX, kHintY, "Esc: menu", presentation::text_style::kHint);
        }
        if (secrets) draw_secrets(origin, view);
        if (warps) draw_warps(origin, view);
        if (told) menu_text().body.draw(canvas, origin + kHintX, kHintY, note, presentation::text_style::kHint);
        return &canvas;
    }

    bool read_keys() {
        std::vector<std::uint8_t> codes;
        if (!hooks.poll(codes, false)) return false;
        for (const std::uint8_t sent : codes) {
            const auto code = static_cast<std::uint8_t>(sent & ~systems::kScanRelease);
            const bool kept = orders.expects_which() || (code >= presentation::kCheatGod && code <= presentation::kCheatBeatBoss) || MenuOrders::is_order(code);  // the game's own are kept where they go in
            if (kept) log.events.push_back({step, sent});
            if (!key(sent)) return false;
        }
        ++step;
        return true;
    }
};

}  // namespace

PlayEnd run_play(Session& game, const PlayHooks& hooks, KeyLog& log) {
    Pass pass{game, hooks, log};
    game.state().show_page = [&](double seconds) {
        pass.show(nullptr);
        hooks.wait(seconds);
    };
    game.state().wait_for_keys = [&] {
        pass.show(nullptr);
        hooks.wait(core::ticks_to_seconds(1));
        core::advance_timer(game.state(), 1);
        pass.in_a_wait = true;
        pass.leaving = !pass.read_keys();
        pass.in_a_wait = false;
        return !pass.leaving;
    };
    for (;;) {
        const std::uint16_t before = game.state().timer_ticks;
        if (!game.next_page()) return pass.leaving ? PlayEnd::Left : PlayEnd::Stopped;
        pass.show(pass.over_the_page(), pass.follow());
        // The keys after the wait, as the original reads them at its loop's head: read before it, a key pressed then waited a pass more.
        hooks.wait(game.page_seconds(before));
        if (!pass.read_keys()) return PlayEnd::Left;
        if (const char* told = pass.orders.carry_out(game); told != nullptr && hooks.notes) {
            pass.note = told;
            pass.note_until = pass.step + kNoteSteps;
        }
        if (pass.change_level != 0) {
            game.change_level_by(pass.change_level);
            pass.change_level = 0;
        }
    }
}

}  // namespace app
