// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <functional>
#include <type_traits>
#include <vector>

#include "core/records.hpp"
#include "core/rng.hpp"

namespace core {

struct Video;

// A dropped marker behind the player, cs:5e18.
struct TrailEntry {
    std::uint16_t x;
    std::uint16_t y;
    std::uint16_t kind;
};

// cs:8022's view, as the player may widen it in Enhanced's widescreen: whole tiles the picture shows past the game's own view on each
// side, so an enemy comes in when the picture does. Zero in Classic, in a replay, in a demo and in every gate.
struct SpawnView {
    int left = 0;
    int right = 0;
    int up = 0;
    int down = 0;
};

// A moving platform as the level's data holds it, ds:9107 on. Its fields overlap by design, so it's kept in the program's layout.
struct Platform {
    std::array<std::uint8_t, 15> bytes;

    std::uint8_t byte(std::size_t at) const { return bytes[at]; }
    void set_byte(std::size_t at, std::uint8_t v) { bytes[at] = v; }
    std::uint16_t word(std::size_t at) const { return static_cast<std::uint16_t>(bytes[at] | bytes[at + 1] << 8); }
    void set_word(std::size_t at, std::uint16_t v) {
        bytes[at] = static_cast<std::uint8_t>(v);
        bytes[at + 1] = static_cast<std::uint8_t>(v >> 8);
    }
};

// The game's state, plain and typed. Fields whose purpose isn't settled keep a neutral name.
// A block of map cells, by rows, and where it goes back.
struct SavedCells {
    std::uint16_t at = 0;
    std::uint8_t width = 0;
    std::uint8_t rows = 0;
    std::vector<std::uint8_t> cells;
};

// Cheats, all off unless asked for. None of it is the game's.
enum class God : std::uint8_t { Off, NoDamage, Untouchable };
struct Cheats {
    static constexpr std::uint8_t kBlinkPages = 8;
    God god = God::Off;           // NoDamage: blows land and cost nothing. Untouchable: they don't land
    bool endless_lives = false;   // a life lost isn't counted
    std::uint8_t blink_left = 0;  // pages the player still blinks white for, after what would have hurt
    bool spares() const { return god != God::Off; }
    void blink() { blink_left = kBlinkPages; }
    // True for a blow that isn't to land, with the blink started in its place.
    bool passes_over() {
        if (god != God::Untouchable) return false;
        blink();
        return true;
    }
};

// The plain part of the game's state: every field a copy of its bytes is a copy of, so a save can write it as it lies.
struct GameState {
    // pad_ members fill what would be padding, kept at zero: the save writes this struct as its bytes (save_file.cpp).
    Rng rng{};

    std::uint16_t player_x{};
    std::uint16_t player_y{};
    std::uint16_t sprite_frame{};  // low 13 bits the frame, top bit the facing
    std::uint16_t speed_x{};
    std::uint8_t speed_x_shift{};
    std::uint8_t pad_before_facing_word{};
    std::uint16_t facing_word{};  // top bit of its low byte the facing
    std::uint8_t move_anim{};
    std::uint8_t pad_before_anim_position{};
    std::uint16_t anim_position{};  // an offset into the program's data
    std::uint16_t speed_y{};
    std::uint8_t ground_anim{};

    std::uint8_t trail_next{};  // counts down, and wraps to the last
    std::array<TrailEntry, 5> trail{};

    std::uint16_t wind{};
    std::uint8_t has_glider{};
    std::uint8_t gliding{};
    std::uint8_t glider_run{};
    std::uint8_t sprite_flags{};
    std::uint8_t attacking{};
    std::uint8_t rise_step{};
    std::uint8_t running_for{};
    std::uint8_t pad_before_frame_count{};
    std::uint16_t frame_count{};
    std::uint8_t camera_held{};
    std::uint8_t any_move_input{};
    std::uint8_t jump_wait{};
    std::uint8_t on_platform{};
    std::uint8_t camera_lock_flags{};

    std::uint8_t input_centre{};  // an input, its action unsettled
    std::uint8_t input_right{};  // right, by the joystick code at cs:0e7c
    std::uint8_t input_left{};  // left, likewise
    std::uint8_t input_up{};
    std::uint8_t input_down{};
    std::uint8_t input_fire{};

    std::uint8_t demo_mode{};
    std::uint8_t any_key{};
    std::uint8_t pad_before_demo_position{};
    std::uint16_t demo_position{};  // bytes into the recording
    std::uint8_t demo_bits{};
    std::uint8_t demo_hold{};
    std::uint8_t demo_over{};
    std::uint8_t pad_before_clock_low{};
    std::uint16_t clock_low{};
    std::uint16_t clock_high{};
    std::uint16_t camera_col{};
    std::uint16_t camera_row{};
    std::uint8_t fine_y{};
    std::uint8_t pad_before_front_page{};
    std::uint16_t front_page{};  // VGA memory offsets, cs:4509 swaps them
    std::uint16_t back_page{};
    std::uint16_t redraw_from{};  // where cs:3d84 copies from, advanced by the caller
    std::uint16_t camera_wrap_col{};  // which column of the circular back copy the camera's at
    std::uint16_t camera_wrap_row{};
    std::uint16_t scroll_base{};
    std::uint8_t scrolled{};
    std::uint8_t redraw_all{};
    std::uint16_t redraw_marker{};
    std::uint8_t camera_catching_x{};
    std::uint8_t camera_catching_y{};
    std::uint16_t camera_target_row{};

    std::uint8_t move_input_copy{};  // ds:4f1b
    std::uint8_t move_override{};    // ds:4f2d: from this up, the state is forced
    std::uint16_t weapon_x{};
    std::uint16_t weapon_y{};
    std::uint16_t weapon_frame{};
    std::uint16_t idle_ticks{};
    std::uint8_t falling_frames{};
    std::uint8_t pad_before_fall_start_y{};
    std::uint16_t fall_start_y{};
    std::uint8_t landed{};
    std::uint8_t pad_before_bumped_tile{};
    std::uint16_t bumped_tile{};  // a map offset, or 0x55aa for none
    std::uint8_t any_climb_input{};
    std::uint8_t weapon{};
    std::uint8_t weapon_reach{};
    std::uint8_t attack_lock{};
    std::uint8_t weapon_charge{};
    std::uint8_t shake_left{};
    std::uint8_t unused_timer{};
    std::uint8_t dying{};
    std::uint8_t warp_ready{};
    std::uint8_t letters_flash{};
    std::uint16_t invincible_left{};
    std::uint16_t sound_sweep{};
    std::uint16_t sound_position{};
    std::uint16_t sound_left{};
    std::uint8_t speaker_sound{};  // cs:1d6c or cs:1d6d: a card plays the samples rather than the speaker

    std::array<Platform, 16> platforms{};
    std::uint8_t pad_before_platform_dx{};
    std::uint16_t platform_dx{};
    std::uint16_t platform_dy{};
    std::uint8_t overlap_seen{};     // ds:a330
    std::uint8_t pad_before_overlap_depth{};
    std::uint16_t overlap_depth{};   // ds:a331
    std::uint8_t overlap_for_weapon{};
    std::uint8_t view_tile_flags{};
    std::uint8_t tiles_animate{};

    std::uint8_t pad_before_timer_ticks{};
    std::uint16_t timer_ticks{};  // cs:1d67, which the frame's pacing waits on
    std::uint8_t timer_phase{};   // cs:1d6b: every fourth tick is the game's clock
    Cheats cheat;
    std::array<std::uint8_t, 0x46> margin_bob{};  // for each bonus the game isn't listing: the steps its bob has gone on in the wider picture
    SpawnView spawn_view;  // the wider view a level's enemies spawn by, if the player asked for it in Enhanced's widescreen
    SpawnView picture_view;  // the tiles Enhanced's wider picture shows past the view: the margin's sprites are noted within it. Play never reads it
    std::uint16_t next_warp_ticks{};  // how long a warp's fades take: machine timing, so a gate may set it. 0 is the usual value.
    std::uint16_t shake{};        // ds:6bf8
    Records records{};

    std::uint16_t stopped_at{};  // the routine a NotWritten came from
    std::array<std::uint8_t, 2> pad_end{};
};
static_assert(std::is_trivially_copyable_v<GameState>, "a save writes it whole");

// And the rest: what it draws on, what grows, and who's listening, which a save writes field by field or not at all.
struct State : GameState {
    Video* video{};  // what's drawn on, if anything. Drawing never changes the game
    std::vector<SavedCells> wall_cells;  // cs:41ca's list, in the free segment there
    std::vector<std::uint8_t> palette_now;  // cs:6772's colours, once it's run. Until then, the level's
    std::function<void(std::uint8_t)> sound_out;  // cs:0282's start, for whoever's playing them. The game reads nothing back
    std::function<void()> sound_toggle;           // F3, cs:1976
    std::function<void(std::uint8_t)> music_wanted;  // cs:02cc from a stage of the game, asked each frame: it changes nothing once that music's playing
    std::function<void(double)> show_page;  // what's on the card, for that long, from within a frame: a warp's wipes. Gates and timed runs need none
    std::function<bool()> wait_for_keys;  // lets keys arrive while the original spins on them. False if the program's leaving. Gates have none.
};

}  // namespace core
