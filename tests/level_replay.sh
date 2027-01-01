#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
# A level from its start under keys the original was played with must show the original's pages. The keys were run through the
# original and what its frame loop showed was hashed (docs/METHOD.md), so this is that comparison, with no emulator. Skips (77) with no game files.
#
#   level_replay.sh BINARY KEYS GOLDEN     GOLDEN: pages=N sha256=H, of the first N lines --loop-hashes writes: each page and the timer
set -u
. "$(dirname "$0")/sha256.sh"
GAME="${LAETOLI_GAME_DATA:-}"
[ -f "${GAME}/PRE2.SQZ" ] || { echo "level_replay: SKIP, no game files"; exit 77; }
T="$(mktemp -d "${TMPDIR:-/tmp}/level_replay.XXXXXX")"
trap 'rm -rf "${T}"' EXIT
pages="$(sed -n 's/^pages=\([0-9]*\) .*/\1/p' "$3")"
want="$(sed -n 's/.* sha256=\([0-9a-f]*\)$/\1/p' "$3")"
[ -n "${pages}" ] && [ -n "${want}" ] || { echo "level_replay: FAIL, $3 isn't pages=N sha256=H"; exit 1; }
"$1" --game-dir "${GAME}" --replay "$2" --loop-hashes "${T}/loop" 2>/dev/null || { echo "level_replay: FAIL, it didn't finish"; exit 1; }
shown="$(wc -l < "${T}/loop" | tr -d ' ')"
[ "${shown}" -ge "${pages}" ] || { echo "level_replay: FAIL, ${shown} pages in the frame loop, the original's ${pages}"; exit 1; }
head -n "${pages}" "${T}/loop" > "${T}/held"
got="$(sha256 "${T}/held")"
[ "${got}" = "${want}" ] || { echo "level_replay: FAIL, not the original's ${pages} pages and timer"; exit 1; }
echo "level_replay: OK, ${pages} pages"
