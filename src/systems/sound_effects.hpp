// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

namespace systems {

// The music's effects the original's player leaves out (it acts on a, b, c, d and f only, cs:2382), played by the High path as the
// modules were written: they're ProTracker modules (M.K.), and those five have ProTracker's meanings. 0xy arpeggio, 1xx and 2xx slides
// in periods that last until the next note, 4xy vibrato, 7xy tremolo, e9x retrigger. Anything else, 8 among them, does nothing.

// What a voice keeps from tick to tick.
struct Tone {
    double period = 0.0;  // the note's period, as slides have moved it
    int vibrato_at = 0;   // place on the sine, 0 to 63
    int vibrato_speed = 0;
    int vibrato_depth = 0;
    int tremolo_at = 0;
    int tremolo_speed = 0;
    int tremolo_depth = 0;
};

// What a tick plays.
struct ToneTick {
    double rate = 1.0;       // times the note's own rate
    int volume = 0;          // 0 to 64
    bool restart = false;    // the sample starts again
};

// One tick of a voice. `effect` is its row's own (0 on a row without one): the command in the high nibble, its parameter below.
// `tick` is 0 at the row's start, `period` the note's in the program's table (0 before any note), `volume` the voice's after the
// original's own a and c, and `new_note` says a note began on this tick.
ToneTick tone_tick(Tone& tone, int effect, int tick, int period, int volume, bool new_note);

}  // namespace systems
