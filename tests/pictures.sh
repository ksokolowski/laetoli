#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
# Enhanced's pictures over the attract demo are the pictures they were: the hash of every one composed, at each style the golden file
# names, is the one it holds. A cut to what a picture costs must leave them alone; a line moves only when a picture is meant to change.
# Skips (77) with no game files.
#
#   pictures.sh BINARY GOLDEN
#   golden lines: PROFILE SCALE ASPECT AREA THREADS KEPT HASH
#   (ASPECT widescreen or classic; THREADS 1 or all; KEPT the megabytes of upscaled parts kept, or - for the machine's own)
set -u
LOOK='"dither_smoothing": "off", "colour_range": "game", "colours": "drawn", "sky": "drawn"'  # the game's own colours, what the pins are of
GAME="${LAETOLI_GAME_DATA:-}"
[ -f "${GAME}/PRE2.SQZ" ] || { echo "pictures: SKIP, no game files"; exit 77; }
BIN="$1"
T="$(mktemp -d "${TMPDIR:-/tmp}/pictures.XXXXXX")"
trap 'rm -rf "${T}"' EXIT
n=0
while read -r profile scale aspect area threads kept want; do
    [ -n "${want}" ] || continue
    n=$((n + 1))
    (
        export XDG_CONFIG_HOME="${T}/${n}"
        mkdir -p "${XDG_CONFIG_HOME}/laetoli"
        wide=""
        [ "${aspect}" = widescreen ] && wide=', "aspect": "widescreen"'
        printf '{"enhanced": "true", "hd_profile": "%s", "render_scale": "%s"%s, %s}\n' "${profile}" "${scale}" "${wide}" "${LOOK}" > "${XDG_CONFIG_HOME}/laetoli/play.json"
        if [ "${threads}" = 1 ]; then
            LAETOLI_UPSCALE_THREADS=1
            export LAETOLI_UPSCALE_THREADS
        fi
        if [ "${kept}" != - ]; then
            LAETOLI_KEPT_MB="${kept}"
            export LAETOLI_KEPT_MB
        fi
        got="$("${BIN}" --game-dir "${GAME}" --timedemo demo --picture-area "${area}" --picture-hash 2>/dev/null | sed -n 's/^picture hash: //p')"
        [ "${got}" = "${want}" ] || echo "pictures: FAIL at ${profile} x${scale} ${aspect} ${area}, threads ${threads}, kept ${kept}: ${got:-none}, golden ${want}" > "${T}/${n}.fail"
    ) &
done < "$2"
wait
[ "${n}" -gt 0 ] || { echo "pictures: FAIL, an empty golden file"; exit 1; }
if ls "${T}"/*.fail > /dev/null 2>&1; then
    cat "${T}"/*.fail
    exit 1
fi
echo "pictures: OK, ${n} styles"
