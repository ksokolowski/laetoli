#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
# Enhanced draws only what changed since the last picture. Over the attract demo, every picture drawn that way must be the picture drawn
# whole: the two runs' hashes of every composed picture are equal, widescreen and not, with one thread and with all; and in a window,
# the hashes of everything it showed. Skips (77) with no game files.
#
#   redraw.sh BINARY
set -u
GAME="${LAETOLI_GAME_DATA:-}"
[ -f "${GAME}/PRE2.SQZ" ] || { echo "redraw: SKIP, no game files"; exit 77; }
BIN="$1"
T="$(mktemp -d "${TMPDIR:-/tmp}/redraw.XXXXXX")"
trap 'rm -rf "${T}"' EXIT
MODE=demo
hash_of() {
    "${BIN}" --game-dir "${GAME}" --timedemo "${MODE}" --picture-area 341x200 --picture-hash "$@" 2>/dev/null | sed -n 's/^picture hash: //p'
}
# Each case at once, in its own settings; a failure leaves a note, read when they've all ended.
same() {
    (
        export XDG_CONFIG_HOME="${T}/$1x$2${3:+w}${MODE}"
        mkdir -p "${XDG_CONFIG_HOME}/laetoli"
        printf '{"enhanced": "true", "hd_profile": "%s", "render_scale": "%s"%s}\n' "$1" "$2" "$3" > "${XDG_CONFIG_HOME}/laetoli/play.json"
        changed="$(hash_of)"
        whole="$(hash_of --whole-pictures)"
        if [ -z "${changed}" ]; then
            echo "redraw: FAIL, no picture hash at $1 x$2 (${MODE})"
        elif [ "${changed}" != "${whole}" ]; then
            echo "redraw: FAIL at $1 x$2${3:+ widescreen} (${MODE}): changed-only ${changed}, whole ${whole}"
        fi > "${XDG_CONFIG_HOME}.said"
    ) &
}
same xbrf 2 ', "aspect": "widescreen"'
same native 2 ''
(
    LAETOLI_UPSCALE_THREADS=1
    export LAETOLI_UPSCALE_THREADS
    same xbrf 3 ', "aspect": "widescreen"'
    # In a window, what it showed, read back: only the changed rows go to the display. SDL's dummy driver stands in for one.
    MODE=window
    SDL_VIDEODRIVER=dummy
    export SDL_VIDEODRIVER
    same xbrf 2 ', "aspect": "widescreen"'
    wait
) &
wait
if [ -n "$(cat "${T}"/*.said)" ]; then
    cat "${T}"/*.said
    exit 1
fi
echo "redraw: OK"
