#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
# Each way back to the title: Beginner's castle, level 15's fall and its pictures, and game over. Skips (77) with no game files.
#
#   ends.sh BINARY GOLDEN
set -u
GAME="${LAETOLI_GAME_DATA:-}"
[ -f "${GAME}/PRE2.SQZ" ] || { echo "ends: SKIP, no game files"; exit 77; }
OUT="$(mktemp "${TMPDIR:-/tmp}/ends.XXXXXX")"
trap 'rm -f "${OUT}"' EXIT
"$1" --game-dir "${GAME}" --ends-trace "${OUT}" || { echo "ends: FAIL, it didn't finish"; exit 1; }
diff "${OUT}" "$2" || { echo "ends: FAIL, not the same ends"; exit 1; }
