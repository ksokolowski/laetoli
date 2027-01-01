#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
# Finding the game: a folder named, a folder asked for once and kept, and saying what's wrong. Skips (77) with no game files.
#
#   first_run.sh BINARY
set -u
GAME="${LAETOLI_GAME_DATA:-}"
[ -f "${GAME}/PRE2.SQZ" ] || { echo "first_run: SKIP, no game files"; exit 77; }
BIN="$1"
T="$(mktemp -d "${TMPDIR:-/tmp}/first_run.XXXXXX")"
trap 'rm -rf "${T}"' EXIT
# Named as the game will name it: Git's sh on Windows hands /tmp/... over as C:/.../Temp/...
T="$(cd "${T}" && { pwd -W 2> /dev/null || pwd; })"
export XDG_CONFIG_HOME="${T}/config" HOME="${T}/home" LAETOLI_NO_SEARCH=1 SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy
F="${XDG_CONFIG_HOME}/laetoli/play.json"
fail() { echo "first_run: FAIL, $1"; exit 1; }
# The first word's what differs in the environment. In a shell, one set before a function's call would stay set after it.
play() { how="$1"; shift; env ${how} "${BIN}" "$@" --level 1 --play level --key-script "5 -f12" --replay-hashes "${T}/pages" 2> "${T}/said"; }
mkdir -p "${T}/empty" "${T}/install/data" "${HOME}"
ln -s "${GAME}" "${T}/install/data/PREH2"
cd "${T}/empty" || exit 1

# With nowhere to look and no one to ask, it says what's wrong and what to do, and stops.
play LAETOLI_NO_GUI=1 && fail "it played with no files"
grep -q 'own copy' "${T}/said" || fail "it didn't say what it needs"
[ ! -e "${F}" ] || fail "it wrote settings for nothing"
# A wrong folder named is said to be wrong, and not looked past.
play LAETOLI_NO_GUI=1 --game-dir "${T}/nowhere" && fail "a wrong folder played"
grep -q "${T}/nowhere" "${T}/said" || fail "it didn't name the folder"

# An install's root works, with its files under data/.
play LAETOLI_NO_GUI=1 --game-dir "${T}/install" || fail "an install's root didn't"
# So do files copied under names in lower case, and a PREH2 folder copied whole.
mkdir -p "${T}/lower" "${T}/whole" "${T}/whole_lower"
for f in "${GAME}"/*; do cp "${f}" "${T}/lower/$(basename "${f}" | tr '[:upper:]' '[:lower:]')"; done
ln -s "${GAME}" "${T}/whole/PREH2"
ln -s "${T}/lower" "${T}/whole_lower/preh2"
for d in lower whole whole_lower; do play LAETOLI_NO_GUI=1 --game-dir "${T}/${d}" || fail "files as copied into ${d} didn't play"; done

# Clicked, the answer's kept, and it isn't asked again.
play "LAETOLI_FORCE_GUI=1 LAETOLI_FIRSTRUN_ANSWER=quit" && fail "Quit played"
[ ! -e "${F}" ] || fail "Quit wrote settings"
play "LAETOLI_FORCE_GUI=1 LAETOLI_FIRSTRUN_ANSWER=locate LAETOLI_FIRSTRUN_DIR=${T}/empty" && fail "a folder with no game played"
[ ! -e "${F}" ] || fail "a folder with no game was kept"
play "LAETOLI_FORCE_GUI=1 LAETOLI_FIRSTRUN_ANSWER=locate LAETOLI_FIRSTRUN_DIR=${T}/install" || fail "the chosen folder didn't play"
grep -q "\"game_dir\": \"${T}/install\"" "${F}" || fail "the chosen folder wasn't kept"
grep -q '"enhanced"' "${F}" && fail "a style was written that nobody chose"
# Olduvai's second question, the style, kept with the folder.
rm -f "${F}"
play "LAETOLI_FORCE_GUI=1 LAETOLI_FIRSTRUN_ANSWER=locate LAETOLI_FIRSTRUN_DIR=${T}/install LAETOLI_FIRSTRUN_STYLE=classic" || fail "Classic didn't play"
grep -q '"enhanced": false' "${F}" || fail "Classic wasn't kept"
rm -f "${F}"
play "LAETOLI_FORCE_GUI=1 LAETOLI_FIRSTRUN_ANSWER=locate LAETOLI_FIRSTRUN_DIR=${T}/install LAETOLI_FIRSTRUN_STYLE=enhanced" || fail "Enhanced didn't play"
grep -q '"hd_profile": "xbrf"' "${F}" || fail "Enhanced wasn't kept"
play LAETOLI_NO_GUI=1 || fail "the kept folder wasn't used"
echo "first_run: OK"
