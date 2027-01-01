#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
# A run's keys give the same pages each time, and it records the keys it was given. Skips (77) with no game files.
#
#   replay.sh BINARY KEYS GOLDEN
set -u
. "$(dirname "$0")/sha256.sh"
GAME="${LAETOLI_GAME_DATA:-}"
[ -f "${GAME}/PRE2.SQZ" ] || { echo "replay: SKIP, no game files"; exit 77; }
T="$(mktemp -d "${TMPDIR:-/tmp}/replay.XXXXXX")"
trap 'rm -rf "${T}"' EXIT
"$1" --game-dir "${GAME}" --replay "$2" --replay-hashes "${T}/one" --record "${T}/keys" || { echo "replay: FAIL, it didn't finish"; exit 1; }
"$1" --game-dir "${GAME}" --replay "${T}/keys" --replay-hashes "${T}/two" || { echo "replay: FAIL, the recording didn't finish"; exit 1; }
cmp "$2" "${T}/keys" || { echo "replay: FAIL, it didn't record what it was given"; exit 1; }
cmp "${T}/one" "${T}/two" || { echo "replay: FAIL, a replay of the recording differs"; exit 1; }
LINES_SEEN="$(wc -l < "${T}/one")"
[ "${LINES_SEEN}" -gt 1000 ] || { echo "replay: FAIL, only ${LINES_SEEN} pages"; exit 1; }
sum="$(sha256 "${T}/one")"
[ "${sum}" = "$(cat "$3")" ] || { echo "replay: FAIL, other pages: ${sum}"; exit 1; }
