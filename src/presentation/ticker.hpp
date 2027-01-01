// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Krzysztof Sokołowski
#pragma once

namespace presentation {

constexpr double kFarBehindSeconds = 0.1;

// When a wait after `previous` ends. Being late is paid back by the next wait, unless it's too late to catch up.
constexpr double next_deadline(double previous, double now, double seconds) {
    const double due = previous + seconds;
    return now > due + kFarBehindSeconds ? now : due;
}

// Whether a page's picture should give way to the next page's rather than be presented: the game paces its pages faster than the
// display refreshes, as the map's 70 a second on a 60 Hz screen, so presenting each would hold the game to the display's rate. Only
// when the page is more than half a refresh behind, and a presented page's own work, `work_seconds`, is less than a page's time, so
// that skipping one catches up; otherwise every page is presented. Never two in a row: a held page's work isn't measured, so a page
// slower than its time would be held each time after, and the picture would stop.
constexpr bool hold_present(double late, double page_seconds, double refresh_seconds, double work_seconds, bool held_last) {
    return !held_last && page_seconds > 0.0 && page_seconds < refresh_seconds && late > refresh_seconds / 2 && work_seconds < page_seconds;
}

// How far a slide's picture is drawn from the last page's place to this one's, 0 to 1, for when it's `seen`, the page `due` then. On a
// display slower than the pages, `lag` later, how late a page is seen after it's due as it goes, less half a page: that place lies
// between two the game has made, so each picture moves as far as the time between them.
constexpr double slide_at(double seen, double due, double page_seconds, double refresh_seconds, double lag) {
    if (page_seconds <= 0.0) return 0.0;
    const double behind = page_seconds < refresh_seconds && lag > page_seconds / 2 ? lag - page_seconds / 2 : 0.0;
    const double t = (seen - due - behind) / page_seconds;
    return t < 0.0 ? 0.0 : t > 1.0 ? 1.0 : t;
}

// How far the `k`th picture between two pages is drawn, after the page's first at `first`: a refresh on from the one before it, as
// a display shows each picture it's given for a refresh, and the A13's present waits for the last one's to begin.
constexpr double between_pages(double first, int k, double refresh_seconds, double page_seconds) {
    if (page_seconds <= 0.0) return 1.0;
    const double t = first + k * refresh_seconds / page_seconds;
    return t > 1.0 ? 1.0 : t;
}

// The first refresh after `when`, on the grid of refreshes `refresh_seconds` apart through `refresh_at`, which `when` isn't before; 0
// if no refresh is known.
constexpr double refresh_after(double refresh_at, double when, double refresh_seconds) {
    if (refresh_at <= 0.0) return 0.0;
    const auto passed = when > refresh_at ? static_cast<long long>((when - refresh_at) / refresh_seconds) : 0;
    return refresh_at + static_cast<double>(passed + 1) * refresh_seconds;
}

// The display's refreshes as presents have shown them: where the last picture is `seen` (0 if not known), how long before a refresh a
// picture must be presented to be seen at it, and how far apart they are.
struct Refreshes {
    double seen = 0.0;
    double lead = 0.0;
    double period = 0.0;
};

// When a picture presented at `when` is first seen: at the first refresh at least the lead after it, and not before the one after the
// last picture's, which it waits for.
constexpr double seen_when(const Refreshes& r, double when) {
    return refresh_after(r.seen, when + r.lead > r.seen ? when + r.lead : r.seen, r.period);
}

// Whether to draw one more picture between pages, begun `at` and presented `between_work` later, though less than a refresh is left
// before the page is `due`: the page's own, presented `page_work` after that, would miss the refresh after the last picture's, which
// would show the last again, and this one would make it.
constexpr bool fills_refresh(const Refreshes& r, double at, double between_work, double due, double page_work) {
    const double next = r.seen + r.period;
    return r.seen > 0.0 && at < due && due + page_work + r.lead > next && at + between_work + r.lead <= next;
}

// Waits on absolute deadlines, so a page's time on screen doesn't drift.
class Ticker {
public:
    Ticker();
    void wait(double seconds);
    // When wait(seconds) would end, if called now.
    double due(double seconds) const;
    // When the last wait ended, or should have: the time the page shown since was due.
    double deadline() const { return deadline_; }
    static double now();
    static void sleep_until(double when);

private:
    double deadline_;
};

}  // namespace presentation
