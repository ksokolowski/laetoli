#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
# What a player is told when the game can't start: the file that's wrong, and a flag's mistake never blamed on the game's files.
# Skips (77) with no game files.
#
#   startup_errors.sh BINARY
set -u
GAME="${LAETOLI_GAME_DATA:-}"
[ -f "${GAME}/PRE2.SQZ" ] || { echo "startup_errors: SKIP, no game files"; exit 77; }
BIN="$1"
T="$(mktemp -d "${TMPDIR:-/tmp}/startup_errors.XXXXXX")"
trap 'rm -rf "${T}"' EXIT
T="$(cd "${T}" && { pwd -W 2> /dev/null || pwd; })"
export XDG_CONFIG_HOME="${T}/config" HOME="${T}/home" LAETOLI_NO_SEARCH=1 LAETOLI_NO_GUI=1 SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy
fail() { echo "startup_errors: FAIL, $1"; exit 1; }
start() { "${BIN}" --game-dir "$1" --level 1 --play level --key-script "5 -f12" 2> "${T}/said"; }
copy() { mkdir -p "$1" && cp "${GAME}"/*.SQZ "${GAME}"/*.TRK "$1/"; }

# A file missing is named.
copy "${T}/missing"
rm "${T}/missing/LEVEL1.SQZ"
start "${T}/missing" && fail "it played with a file missing"
grep -q 'LEVEL1.SQZ' "${T}/said" || fail "it didn't name the missing file"

# Another release of the game is refused as that, naming the program's file.
copy "${T}/other"
size="$(wc -c < "${T}/other/PRE2.SQZ")"
printf '\001' | dd of="${T}/other/PRE2.SQZ" bs=1 seek=$((size - 1)) conv=notrunc 2> /dev/null
cmp -s "${GAME}/PRE2.SQZ" "${T}/other/PRE2.SQZ" && printf '\002' | dd of="${T}/other/PRE2.SQZ" bs=1 seek=$((size - 1)) conv=notrunc 2> /dev/null
start "${T}/other" && fail "it played another release"
grep -q "PRE2.SQZ.*isn't supported" "${T}/said" || fail "it didn't say this release isn't supported"

# A flag's value that isn't one is a flag's mistake: the usage, and nothing said of the game's files.
"${BIN}" --game-dir "${GAME}" --route-take x:y > /dev/null 2> "${T}/said"
[ $? -eq 2 ] || fail "a bad flag's value wasn't refused as a flag"
grep -qi "game's data" "${T}/said" && fail "a bad flag was blamed on the game's data"

# The files as they are still play.
start "${GAME}" || fail "the game's own files didn't play"
echo "startup_errors: OK"
