// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#include <array>

#include "core/program_data.hpp"
#include "doctest.h"
#include "systems/demo.hpp"
#include "systems/keyboard.hpp"
#include "systems/player.hpp"
#include "core/timer.hpp"

namespace {

const core::ProgramData& no_program() {
    static std::array<std::uint8_t, 0x10000> bytes{};
    static const core::ProgramData program(bytes.data());
    return program;
}

void put_word(core::State& s, std::size_t index, std::uint16_t v) { s.records.set_w(static_cast<std::uint16_t>(0x3f + index * 2), v); }

core::State playing() {
    core::State s{};
    s.demo_mode = 1;
    return s;
}

core::State played() {
    core::State s{};
    s.records.set_b(0x27e4, 0xff);  // no joystick
    return s;
}

}  // namespace

TEST_CASE("a word's inputs hold for its count, then the next word plays") {
    core::State s = playing();
    put_word(s, 0, 0x0102);  // the second input, for one more call
    put_word(s, 1, 0x0001);
    CHECK(systems::read_input(s) == systems::Step::Done);
    CHECK(s.input_right == 1);
    CHECK(s.input_left == 0);
    systems::read_input(s);
    CHECK(s.input_right == 1);
    systems::read_input(s);
    CHECK(s.input_right == 0);
    CHECK(s.input_left == 1);
}

TEST_CASE("the end marker and a key both end the demo") {
    core::State s = playing();
    put_word(s, 0, 0x55aa);
    systems::read_input(s);
    CHECK(s.demo_over == 1);
    core::State key = playing();
    key.any_key = 1;
    systems::read_input(key);
    CHECK(key.demo_over == 1);
}

TEST_CASE("a key sets its place in the table, and its release clears it") {
    core::State s{};
    CHECK(systems::key_event(s, 0x4d));
    CHECK(systems::key_held(s, 0x4d));
    CHECK(s.any_key == 0x4d);
    CHECK(systems::key_event(s, 0x4d | systems::kScanRelease));
    CHECK_FALSE(systems::key_held(s, 0x4d));
    CHECK(s.any_key == (0x4d | systems::kScanRelease));
}

TEST_CASE("Esc leaves the program") {
    core::State s{};
    CHECK_FALSE(systems::key_event(s, 1));
    CHECK(systems::key_event(s, 1 | systems::kScanRelease));
}

TEST_CASE("each of an input's keys sets it") {
    for (const std::uint8_t key : {0x4d, 0x79, 0x4e, 0x27}) {
        core::State s = played();
        systems::key_event(s, key);
        systems::read_input(s);
        CHECK(s.input_right == 0xff);
        CHECK(s.input_left == 0);
    }
}

TEST_CASE("the same inputs add to the word's hold, and new ones start a word") {
    core::State s = played();
    s.records.set_b(0x2d8a, 7);
    systems::key_event(s, 0x4d);
    systems::read_input(s);
    CHECK(s.records.b(0x83e) == 7);
    CHECK(s.demo_position == 2);
    CHECK(s.records.w(0x3f) == 0x0002);
    systems::read_input(s);
    CHECK(s.demo_position == 2);
    CHECK(s.records.w(0x3f) == 0x0102);
    systems::key_event(s, 0x4d | systems::kScanRelease);
    systems::read_input(s);
    CHECK(s.demo_position == 4);
    CHECK(s.records.w(0x41) == 0);
}

TEST_CASE("a full hold starts a new word") {
    core::State s = played();
    s.demo_position = 2;
    s.records.set_w(0x3f, 0xff00);
    systems::read_input(s);
    CHECK(s.demo_position == 4);
    CHECK(s.records.w(0x3f) == 0xff00);
}

TEST_CASE("the recording stops short of what ends the table") {
    core::State s = played();
    s.demo_position = 0x7fc;
    s.records.set_w(0x83b, 0x1234);
    systems::read_input(s);
    CHECK(s.demo_position == 0x7fc);
    CHECK(s.records.w(0x83b) == 0x1234);
}

TEST_CASE("a joystick isn't written") {
    core::State s{};
    CHECK(systems::read_input(s) == systems::Step::NotWritten);
    CHECK(s.stopped_at == 0x0d6b);
}

TEST_CASE("P pauses until it's been released, pressed and released again, and the clock runs on") {
    core::State s = played();
    systems::key_event(s, 0x19);
    int waits = 0;
    s.wait_for_keys = [&] {
        ++waits;
        core::advance_timer(s, 1);
        systems::key_event(s, waits == 2 ? 0x19 : 0x19 | systems::kScanRelease);
        return true;
    };
    bool over = false;
    CHECK(systems::keys_before_moving(s, no_program(), over) == systems::Step::Done);
    CHECK_FALSE(over);
    CHECK(waits == 3);
    CHECK(s.timer_ticks == 3);
}

TEST_CASE("leaving during a pause stops the frame") {
    core::State s = played();
    systems::key_event(s, 0x19);
    s.wait_for_keys = [] { return false; };
    bool over = false;
    CHECK(systems::keys_before_moving(s, no_program(), over) == systems::Step::NotWritten);
}

TEST_CASE("F1 gives up a life, and with none left, the game") {
    core::State s = played();
    s.records.set_b(0x27d8, 2);
    s.records.set_b(0x27d6, 3);
    systems::key_event(s, 0x3b);
    bool over = false;
    systems::keys_before_moving(s, no_program(), over);
    CHECK(over);
    CHECK(s.records.b(0x27d8) == 1);
    CHECK(s.records.b(0x27d6) == 0);
    CHECK(s.dying == 1);
    core::State last = played();
    systems::key_event(last, 0x3b);
    systems::keys_before_moving(last, no_program(), over);
    CHECK(last.demo_over == 1);
    CHECK(last.dying == 0xff);
}

TEST_CASE("Ctrl, Alt and W alone stop at their screen") {
    core::State s = played();
    for (const std::uint8_t key : {0x1d, 0x38, 0x11}) systems::key_event(s, key);
    bool over = false;
    CHECK(systems::keys_before_moving(s, no_program(), over) == systems::Step::NotWritten);
    CHECK(s.stopped_at == 0x2505);
    systems::key_event(s, 0x20);
    CHECK(systems::keys_before_moving(s, no_program(), over) == systems::Step::Done);
}
