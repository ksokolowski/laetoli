#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
# Enhanced's picture of a level page, of the title and of the walk before the demo, at its scalers, half way between two pages, and widescreen, pinned; and Classic's pages unmoved by it. Skips (77) with no game files.
#
#   enhanced.sh BINARY GOLDEN
set -u
. "$(dirname "$0")/sha256.sh"
GAME="${LAETOLI_GAME_DATA:-}"
[ -f "${GAME}/PRE2.SQZ" ] || { echo "enhanced: SKIP, no game files"; exit 77; }
BIN="$1"; GOLDEN="$2"
T="$(mktemp -d "${TMPDIR:-/tmp}/enhanced.XXXXXX")"
trap 'rm -rf "${T}"' EXIT
export XDG_CONFIG_HOME="${T}/config"
mkdir -p "${XDG_CONFIG_HOME}/laetoli"
LOOK='"dither_smoothing": "off", "colour_range": "game", "colours": "drawn", "sky": "drawn"'  # the game's own colours, what the pins are of
shot() {
    printf '{"enhanced": "true", "hd_profile": "%s", "render_scale": "%s", %s}\n' "$1" "$2" "${LOOK}" > "${XDG_CONFIG_HOME}/laetoli/play.json"
    shift 2
    "${BIN}" --game-dir "${GAME}" "$@" --replay-hashes "${T}/pages" --last-shot "${T}/shot.png" 2>/dev/null || { echo "enhanced: FAIL, a run didn't finish"; exit 1; }
    sha256 "${T}/shot.png"
}
wide() {
    printf '{"enhanced": "true", "hd_profile": "%s", "render_scale": "%s", "aspect": "widescreen", %s}\n' "$1" "$2" "${LOOK}" > "${XDG_CONFIG_HOME}/laetoli/play.json"
    shift 2
    "${BIN}" --game-dir "${GAME}" "$@" --replay-hashes "${T}/pages" --last-shot "${T}/wide.png" 2>/dev/null || { echo "enhanced: FAIL, a wide run didn't finish"; exit 1; }
    sha256 "${T}/wide.png"
}
wide_between() {
    printf '{"enhanced": "true", "hd_profile": "%s", "render_scale": "%s", "aspect": "widescreen", %s}\n' "$1" "$2" "${LOOK}" > "${XDG_CONFIG_HOME}/laetoli/play.json"
    shift 2
    "${BIN}" --game-dir "${GAME}" "$@" --replay-hashes "${T}/pages" --between-shot "${T}/between.png" 2>/dev/null || { echo "enhanced: FAIL, no wide picture between the last two pages"; exit 1; }
    sha256 "${T}/between.png"
}
between() {
    printf '{"enhanced": "true", "hd_profile": "%s", "render_scale": "%s", %s}\n' "$1" "$2" "${LOOK}" > "${XDG_CONFIG_HOME}/laetoli/play.json"
    shift 2
    "${BIN}" --game-dir "${GAME}" "$@" --replay-hashes "${T}/pages" --between-shot "${T}/between.png" 2>/dev/null || { echo "enhanced: FAIL, no picture between the last two pages"; exit 1; }
    sha256 "${T}/between.png"
}
{
    shot omniscale 4 --level 1 --play level --key-script "40 +right 80 -right 20 -f12"
    shot mmpx 2 --level 1 --play level --key-script "40 +right 80 -right 20 -f12"
    shot xbrf 4 --level 6 --play level --checkpoint 0xf0,0x7e0 --key-script "20 f1 200 -f12"
    shot omniscale 4 --play game --key-script "900 -f12"
    # Smooth motion's picture half way from a page to the next, where the view moves 16 pixels.
    between xbrf 4 --play demo --key-script "328 -f12"
    # And where level 1's tiger changes to a wider frame: it moves by its record, not by its frame's corner.
    between xbrf 4 --level 1 --play level --key-script "40 +right 6 -f12"
    # Widescreen: the map around the view, the picture moved along to stay on it. At 21:9, walking on level 1; at the level's start,
    # taller too, all of it map; on level 6, black past where the camera goes.
    wide xbrf 2 --level 1 --play level --key-script "40 +right 80 -right 20 -f12" --picture-area 466x200
    wide xbrf 2 --level 1 --play level --key-script "20 -f12" --picture-area 466x260
    wide xbrf 2 --level 6 --play level --key-script "20 -f12" --picture-area 466x260
    # The forest, level 4's start: past its backdrop's top, the trees mirrored and darkened, and below its row 175 the same; a tall
    # picture, and a wide one.
    wide xbrf 2 --level 4 --play level --key-script "20 -f12" --picture-area 320x344
    wide xbrf 2 --level 4 --play level --key-script "20 -f12" --picture-area 560x200
    # Level 4, walking right: in the left margin, an enemy the game doesn't draw is behind the big tree's front tiles, as in the view.
    wide xbrf 2 --level 4 --play level --key-script "40 +right 120 -f12" --picture-area 560x240
    # Level 11's start, on a tall picture: below the backdrop's row 175 the feast mirrored and darkened, with no band of its last rows' blue.
    wide xbrf 2 --level 11 --play level --key-script "20 -f12" --picture-area 320x344
    # Level 10's arena is smaller than the picture: the spare is on the left, where its bricks go on, the minotaur's wall at the edge.
    wide xbrf 2 --level 10 --play level --key-script "40 +right 600 -right 20 -f12" --picture-area 365x205
    # And half way between two demo pages in it.
    wide_between xbrf 2 --play demo --key-script "328 -f12" --picture-area 466x260
    # The walk before the demo, half way between two pages: the chase, being chased back, and that widescreen, its sides filled. Only
    # these are the walk's own picture, its sprites in a level's colours: a last shot of it is the page drawn whole.
    between xbrf 2 --play game --key-script "2010 -f12"
    between xbrf 2 --play game --key-script "2090 -f12"
    wide_between xbrf 2 --play game --key-script "2100 -f12" --picture-area 426x240
    # A life lost, in its wipe: a page with no layers, upscaled whole, and the bar still in the run's face.
    shot xbrf 2 --level 1 --play level --key-script "30 f1 10 -f12"
    # A level's summary, reached by the cheats' Finish the level: its words and numbers in the face.
    shot xbrf 2 --level 1 --play level --cheats on --key-script "60 f7 5 down 5 down 5 down 5 down 5 down 5 down 5 down 5 enter 150 -f12"
    # A life lost, widescreen: its close and its open the wide picture's size, made from the pages before and from the back page.
    wide xbrf 2 --level 1 --play level --key-script "30 f1 4 -f12" --picture-area 466x200
    wide xbrf 2 --level 1 --play level --key-script "30 f1 14 -f12" --picture-area 466x200
    # And half way between two of the open's steps: it goes at the display's rate.
    wide_between xbrf 2 --level 1 --play level --key-script "30 f1 14 -f12" --picture-area 466x200
    # The effects' scores and multipliers in the bar's face, in their sprites' colours: five scores in the demo's cave, then x2 and x3.
    wide xbrf 4 --play demo --key-script "1700 -f12" --picture-area 426x240
    shot xbrf 2 --play demo --key-script "790 -f12"
} > "${T}/got"
cmp -s "${T}/got" "${GOLDEN}" || { echo "enhanced: FAIL, other pictures:"; cat "${T}/got"; exit 1; }
# The last two again with a budget smaller than a picture: every part not on the page before is forgotten, and made again the same.
{
    LAETOLI_KEPT_MB=1 && export LAETOLI_KEPT_MB
    wide xbrf 4 --play demo --key-script "1700 -f12" --picture-area 426x240
    shot xbrf 2 --play demo --key-script "790 -f12"
    unset LAETOLI_KEPT_MB
} > "${T}/tight"
tail -n 2 "${T}/got" | cmp -s - "${T}/tight" || { echo "enhanced: FAIL, other pictures with parts forgotten"; exit 1; }
echo "enhanced: OK"
