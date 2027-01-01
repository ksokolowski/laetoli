#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
# A level kept and gone back to plays on to the same pages as one never left. Skips (77) with no game files.
#
#   quicksave.sh BINARY
set -u
GAME="${LAETOLI_GAME_DATA:-}"
[ -f "${GAME}/PRE2.SQZ" ] || { echo "quicksave: SKIP, no game files"; exit 77; }
BIN="$1"
T="$(mktemp -d "${TMPDIR:-/tmp}/quicksave.XXXXXX")"
trap 'rm -rf "${T}"' EXIT
export XDG_CONFIG_HOME="${T}/config"
fail() { echo "quicksave: FAIL, $1"; exit 1; }
run() { out="$1"; shift; "${BIN}" --game-dir "${GAME}" --play level "$@" --replay-hashes "${T}/${out}" --record "${T}/${out}.keys" 2>/dev/null || fail "a run didn't finish: $*"; }
TAIL=70  # pages from the end, all after the save or the load

# Level 1: walk, keep, walk on. Then the same, but wandering off and going back before the walk on.
ON="+right 80 -right 5 +up 20 -up 40 +right 60 -right 40 -f12"
run straight --level 1 --key-script "40 +right 60 -right 5 f6 5 ${ON}"
run back --level 1 --key-script "40 +right 60 -right 5 f6 5 +left 50 -left 10 +up 10 -up 30 f9 5 ${ON}"
run astray --level 1 --key-script "40 +right 60 -right 5 f6 5 +left 50 -left 10 +up 10 -up 30 ${ON}"
[ "$(grep -c . "${T}/straight")" -gt $((TAIL + 60)) ] || fail "the run is too short to say anything"
tail -n ${TAIL} "${T}/straight" > "${T}/a"; tail -n ${TAIL} "${T}/back" > "${T}/b"; tail -n ${TAIL} "${T}/astray" > "${T}/c"
cmp -s "${T}/a" "${T}/b" || fail "after going back, the pages aren't the ones that followed the save"
! cmp -s "${T}/a" "${T}/c" || fail "the wandering changed nothing, so the test says nothing"
# Both are in the log, and a replay of it keeps and goes back at the same pages.
grep -q '"code":110}' "${T}/back.keys" && grep -q '"code":111}' "${T}/back.keys" || fail "the save or the load isn't in the log"
"${BIN}" --game-dir "${GAME}" --replay "${T}/back.keys" --replay-hashes "${T}/again" 2>/dev/null || fail "the replay didn't finish"
n="$(grep -c . "${T}/again")"; [ "${n}" -gt "${TAIL}" ] || fail "the replay is too short"
head -n $((n - 70)) "${T}/again" > "${T}/again.head"; head -n $((n - 70)) "${T}/back" > "${T}/back.head"
cmp -s "${T}/again.head" "${T}/back.head" || fail "the replay's pages aren't the run's"
# Going back with nothing kept is nothing, and so is keeping in a demo.
run plain --level 1 --key-script "40 +right 60 -right 5 2 5 ${ON}"  # the 2 is the steps a key word takes
run nothing --level 1 --key-script "40 +right 60 -right 5 f9 5 ${ON}"
tail -n ${TAIL} "${T}/plain" > "${T}/d"; tail -n ${TAIL} "${T}/nothing" > "${T}/e"
cmp -s "${T}/d" "${T}/e" || fail "a load with nothing kept changed the run"
# Across levels: level 2 reached by the cheats' warp and kept, level 3 gone on to, and back to level 2 as it was.
WARP="f7 5 down 5 down 5 down 5 down 5 down 5 right 5 enter 60"
run two --level 1 --cheats on --key-script "40 ${WARP} +right 30 -right 5 f6 5 ${ON}"
run two_back --level 1 --cheats on --key-script "40 ${WARP} +right 30 -right 5 f6 5 ${WARP} +right 40 -right 5 f9 5 ${ON}"
tail -n ${TAIL} "${T}/two" | grep -v '^m ' > "${T}/f"; tail -n ${TAIL} "${T}/two_back" | grep -v '^m ' > "${T}/g"
[ "$(grep -c . "${T}/f")" = "${TAIL}" ] || fail "a menu's pages are in the tail"
cmp -s "${T}/f" "${T}/g" || fail "back from another level, the pages aren't the ones that followed the save"
# To a file, and from it in another run: the pages that follow are the ones that followed the save. A script has no file unless
# it's told one.
S="${T}/save/one.sav"
run kept --level 1 --save-file "${S}" --key-script "40 +right 60 -right 5 f6 5 ${ON}"
[ -s "${S}" ] || fail "the save wasn't written"
run fresh --level 1 --save-file "${S}" --key-script "20 f9 5 ${ON}"
tail -n ${TAIL} "${T}/kept" > "${T}/h"; tail -n ${TAIL} "${T}/fresh" > "${T}/i"
cmp -s "${T}/h" "${T}/i" || fail "loaded from the file in another run, the pages aren't the ones that followed the save"
# From another level, too: the save says which it is.
run from3 --level 3 --save-file "${S}" --key-script "20 f9 5 ${ON}"
tail -n ${TAIL} "${T}/from3" > "${T}/j"
cmp -s "${T}/h" "${T}/j" || fail "loaded from the file in level 3, the pages aren't level 1's"
# And from GOG's copy of the game to the 1995 CD's, where that's here.
if [ -f "${LAETOLI_CD_DATA:-}/PRE2.SQZ" ]; then
    "${BIN}" --game-dir "${LAETOLI_CD_DATA}" --play level --level 1 --save-file "${S}" --key-script "20 f9 5 ${ON}" --replay-hashes "${T}/cd" 2> /dev/null || fail "the CD's copy didn't finish"
    tail -n ${TAIL} "${T}/cd" > "${T}/l"
    cmp -s "${T}/h" "${T}/l" || fail "loaded with the CD's copy, the pages aren't the ones that followed the save"
fi
# A file that isn't whole is nothing, and the run goes on as if there were none.
head -c 2000 "${S}" > "${T}/cut.sav"
run cut --level 1 --save-file "${T}/cut.sav" --key-script "40 +right 60 -right 5 f9 5 ${ON}"
tail -n ${TAIL} "${T}/cut" > "${T}/k"
cmp -s "${T}/e" "${T}/k" || fail "a save cut short changed the run"
printf 'not a save at all' > "${T}/junk.sav"
run junk --level 1 --save-file "${T}/junk.sav" --key-script "40 +right 60 -right 5 f9 5 ${ON}"
tail -n ${TAIL} "${T}/junk" > "${T}/l"
cmp -s "${T}/e" "${T}/l" || fail "a file that isn't a save changed the run"
# The menus ask for the same: Save and Load in the pause menu, and Continue on the title, which starts from the file.
run by_menu --level 1 --key-script "40 +right 60 -right 5 esc 5 down 5 down 5 down 5 enter 5 +left 50 -left 10 +up 10 -up 30 esc 5 down 5 down 5 down 5 down 5 enter 5 ${ON}"
tail -n ${TAIL} "${T}/by_menu" | grep -v '^m ' > "${T}/n"
cmp -s "${T}/a" "${T}/n" || fail "saved and loaded by the pause menu, the pages aren't the ones that followed the save"
run continued --play game --save-file "${S}" --key-script "300 esc 10 down 5 down 5 enter 5 ${ON}"
tail -n ${TAIL} "${T}/continued" > "${T}/o"
cmp -s "${T}/h" "${T}/o" || fail "continued from the title, the pages aren't the ones that followed the save"
# With no file told, a script writes none.
[ ! -e "${XDG_CONFIG_HOME}/laetoli/saves" ] || fail "a script wrote the player's save"
ls -la "${S}" | awk '{print "quicksave: the file is", $5, "bytes"}'
echo "quicksave: OK"
