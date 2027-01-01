#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
# Where a way out of a level leads, and the music on the way. The same routes were held to the original (docs/METHOD.md). Skips (77) with no game files.
#
#   route.sh BINARY LEVEL PICKUP:KIND GOLDEN
set -u
GAME="${LAETOLI_GAME_DATA:-}"
[ -f "${GAME}/PRE2.SQZ" ] || { echo "route: SKIP, no game files"; exit 77; }
OUT="$(mktemp "${TMPDIR:-/tmp}/route.XXXXXX")"
trap 'rm -f "${OUT}"' EXIT
"$1" --game-dir "${GAME}" --level "$2" --route-trace "${OUT}" --route-take "$3" || { echo "route: FAIL, it didn't finish"; exit 1; }
diff "${OUT}" "$4" || { echo "route: FAIL, not the same route"; exit 1; }
