#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
# Through a level's end by the cheats' Finish the level: the summary, the map and the next level, with no page held for as long as
# they took. Skips (77) with no game files.
#
#   level_end.sh BINARY
set -u
GAME="${LAETOLI_GAME_DATA:-}"
[ -f "${GAME}/PRE2.SQZ" ] || { echo "level_end: SKIP, no game files"; exit 77; }
BIN="$1"
T="$(mktemp -d "${TMPDIR:-/tmp}/level_end.XXXXXX")"
trap 'rm -rf "${T}"' EXIT
export XDG_CONFIG_HOME="${T}/config"
fail() { echo "level_end: FAIL, $1"; exit 1; }
# The cheats' eighth row, then keys through the summary and the map.
FINISH="f7 5 down 5 down 5 down 5 down 5 down 5 down 5 down 5 enter"
ON="400 enter 200 enter 300 enter 200 enter 300 enter 300 enter 300 enter 200 -f12"
said() { "${BIN}" --game-dir "${GAME}" --play level --cheats on "$@" --replay-hashes "${T}/pages" --say-waits 2>&1 | grep 'longest page wait' || fail "a run didn't finish: $*"; }

# Level 1 ends in a summary and a map, and level 2 begins at once: the longest wait is a page's own, well under a second.
line="$(said --level 1 --key-script "60 ${FINISH} ${ON}")"
echo "${line}" | grep -q 'ended on level 2$' || fail "level 1 finished didn't reach level 2: ${line}"
wait_ms="$(echo "${line}" | sed 's/longest page wait: \([0-9]*\) ms.*/\1/')"
[ "${wait_ms}" -lt 1000 ] || fail "a page was held ${wait_ms} ms after the summary"
# Without the cheat the same keys stay on level 1, so the first check says something.
line="$(said --level 1 --key-script "60 ${ON}")"
echo "${line}" | grep -q 'ended on level 1$' || fail "level 1 was left with no way out taken: ${line}"
# From level 11 on there's no summary and no map: a wipe, and the next.
line="$(said --level 11 --key-script "60 ${FINISH} ${ON}")"
echo "${line}" | grep -q 'ended on level 12$' || fail "level 11 finished didn't reach level 12: ${line}"
wait_ms="$(echo "${line}" | sed 's/longest page wait: \([0-9]*\) ms.*/\1/')"
[ "${wait_ms}" -lt 1000 ] || fail "a page was held ${wait_ms} ms after level 11's wipe"
# The cheat is in the log, and its replay ends where the run did.
"${BIN}" --game-dir "${GAME}" --level 1 --play level --cheats on --key-script "60 ${FINISH} ${ON}" --replay-hashes "${T}/run" --record "${T}/keys" 2>/dev/null || fail "the recorded run didn't finish"
grep -q '"code":125}' "${T}/keys" || fail "the cheat isn't in the log"
"${BIN}" --game-dir "${GAME}" --replay "${T}/keys" --replay-hashes "${T}/again" 2>/dev/null || fail "the replay didn't finish"
n="$(grep -vc '^m ' "${T}/run")"; m="$(grep -vc '^m ' "${T}/again")"; [ "${m}" -lt "${n}" ] && n="${m}"
grep -v '^m ' "${T}/run" | head -n $((n - 70)) > "${T}/a"; grep -v '^m ' "${T}/again" | head -n $((n - 70)) > "${T}/b"
cmp -s "${T}/a" "${T}/b" || fail "the replay's pages aren't the run's"
echo "level_end: OK"
