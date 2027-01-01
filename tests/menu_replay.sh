#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
# A menu leaves no mark on the game: a run with one in it replays to the same pages with none, and a key held through one doesn't stick. Skips (77) with no game files.
#
#   menu_replay.sh BINARY
set -u
. "$(dirname "$0")/sha256.sh"
GAME="${LAETOLI_GAME_DATA:-}"
[ -f "${GAME}/PRE2.SQZ" ] || { echo "menu_replay: SKIP, no game files"; exit 77; }
BIN="$1"
T="$(mktemp -d "${TMPDIR:-/tmp}/menu_replay.XXXXXX")"
trap 'rm -rf "${T}"' EXIT
export XDG_CONFIG_HOME="${T}/config"
run() { out="$1"; shift; "${BIN}" --game-dir "${GAME}" --level 1 --play level "$@" --replay-hashes "${out}" 2>/dev/null || { echo "menu_replay: FAIL, a run didn't finish"; exit 1; }; }
pages() { grep -v '^m ' "$1" | head -n "$2"; }
# Up to the shorter's end: a walk with a menu in it has its passes at the end to run out differently.
same() {
    n="$(grep -vc '^m ' "$1")"; other="$(grep -vc '^m ' "$2")"; [ "${other}" -lt "${n}" ] && n="${other}"
    [ "${n}" -ge "$4" ] || { echo "menu_replay: FAIL, only ${n} pages to compare"; exit 1; }
    [ "$(pages "$1" "${n}" | sha256)" = "$(pages "$2" "${n}" | sha256)" ] || { echo "menu_replay: FAIL, $3"; exit 1; }
}

# Into a menu and out, moving before and after, then quitting to the title and on into the title's pages.
run "${T}/with" --key-script "30 right 30 esc 5 down 5 up 5 enter 30 left 30 esc 5 down 5 down 5 down 5 down 5 down 5 enter 5 enter 5 down 5 enter 100" --record "${T}/keys"
grep -q '"code":118' "${T}/keys" || { echo "menu_replay: FAIL, quitting to the title isn't in the log"; exit 1; }
if grep -q '"code":1}' "${T}/keys"; then echo "menu_replay: FAIL, the menu key was kept"; exit 1; fi
run "${T}/again" --replay "${T}/keys"
[ "$(grep -c '^m ' "${T}/again")" = 0 ] || { echo "menu_replay: FAIL, a replay showed a menu"; exit 1; }
same "${T}/with" "${T}/again" "the replay's pages aren't the run's" 150

# A key held as the menu opens is let go there, as if the player had, and its real release later is nothing.
run "${T}/held" --key-script "+right 30 esc 5 enter 5 -right 100"
run "${T}/let_go" --key-script "+right 30 -right 100"
same "${T}/held" "${T}/let_go" "a key held through a menu stuck" 80
# The cheats go in the log too: god and endless lives, a bonus given, the lights and a warp.
"${BIN}" --game-dir "${GAME}" --level 1 --play level --cheats on --key-script "30 f7 5 right 5 right 5 down 5 enter 5 down 5 down 5 enter 5 enter 40 f7 5 down 5 down 5 down 5 down 5 enter 40 f7 5 down 5 down 5 down 5 down 5 down 5 right 5 right 5 enter 60 -f12" --replay-hashes "${T}/cheat_run" --record "${T}/cheat_keys" 2>/dev/null || { echo "menu_replay: FAIL, the cheats' run didn't finish"; exit 1; }
for code in 125 123 122; do grep -q "\"code\":${code}}" "${T}/cheat_keys" || { echo "menu_replay: FAIL, cheat ${code} isn't in the log"; exit 1; }; done
"${BIN}" --game-dir "${GAME}" --replay "${T}/cheat_keys" --replay-hashes "${T}/cheat_again" 2>/dev/null || { echo "menu_replay: FAIL, the cheats' replay didn't finish"; exit 1; }
same "${T}/cheat_run" "${T}/cheat_again" "the cheats' replay isn't its run" 100
# With cheats off, F7 does nothing.
run "${T}/off" --key-script "30 f7 5 -f12"
[ "$(grep -c '^m ' "${T}/off")" = 0 ] || { echo "menu_replay: FAIL, F7 opened the cheats with them off"; exit 1; }
echo "menu_replay: OK"
