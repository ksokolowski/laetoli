#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
# The attract demo, flat out, must show the pages it's known to show. Its golden file was held to the original's own pages (docs/METHOD.md),
# so this is that comparison, with no capture and no emulator. In a window, SDL's dummy driver stands in for a display: that holds the
# run, not the picture. Skips (77) with no game files.
#
#   timedemo.sh BINARY GOLDEN [demo|window]
set -u
GAME="${LAETOLI_GAME_DATA:-}"
MODE="${3:-demo}"
[ -f "${GAME}/PRE2.SQZ" ] || { echo "timedemo: SKIP, no game files"; exit 77; }
[ "${MODE}" = window ] && export SDL_VIDEODRIVER=dummy
OUT="$("$1" --game-dir "${GAME}" --timedemo "${MODE}")" || { echo "timedemo: FAIL, it didn't finish"; exit 1; }
RUN="$(printf '%s\n' "${OUT}" | sed -n 1p)"
if [ "${RUN}" != "$(cat "$2")" ]; then
    echo "timedemo: FAIL, not the same run"
    echo "  this run: ${RUN}"
    echo "  golden:   $(cat "$2")"
    exit 1
fi
printf '%s\n' "${OUT}" | sed -n '2,$p'
