#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
# Options change nothing on disk until Apply, and what they don't know about stays. Skips (77) with no game files.
#
#   menu_settings.sh BINARY
set -u
GAME="${LAETOLI_GAME_DATA:-}"
[ -f "${GAME}/PRE2.SQZ" ] || { echo "menu_settings: SKIP, no game files"; exit 77; }
BIN="$1"
T="$(mktemp -d "${TMPDIR:-/tmp}/menu_settings.XXXXXX")"
trap 'rm -rf "${T}"' EXIT
export XDG_CONFIG_HOME="${T}/config"
F="${XDG_CONFIG_HOME}/laetoli/play.json"
fail() { echo "menu_settings: FAIL, $1"; exit 1; }
walk() { "${BIN}" --game-dir "${GAME}" --level 1 --play level "$@" --replay-hashes "${T}/pages" 2>/dev/null || fail "a run didn't finish: $*"; }
start() { rm -rf "${XDG_CONFIG_HOME}"; mkdir -p "${XDG_CONFIG_HOME}/laetoli"; [ $# = 0 ] || printf '%s\n' "$1" > "${F}"; }

# In to the sound's music row: Options, Sound (after Style and Video), down once.
IN="10 esc 5 down 5 enter 5 down 5 down 5 enter 5 down 5"
OUT="esc 5 esc 5"  # back to the question

start
walk --key-script "${IN} left 5 ${OUT} enter 5 esc 5"
grep -q '"music_volume": 95' "${F}" || fail "Apply didn't write the volume"

start '{"from_a_later_version": "kept", "key_left": "J,K", "music_volume": 50}'
walk --key-script "${IN} left 5 ${OUT} enter 5 esc 5"
grep -q '"music_volume": 45' "${F}" || fail "Apply didn't change the volume"
grep -q '"from_a_later_version": "kept"' "${F}" || fail "a setting it doesn't know went"
grep -q '"key_left": "J,K"' "${F}" || fail "a setting it didn't change went"

start
walk --key-script "${IN} left 5 ${OUT} down 5 enter 5 esc 5"
[ ! -e "${F}" ] || fail "Discard wrote the file"

start
walk --key-script "${IN} left 5 right 5 ${OUT} esc 5"
[ ! -e "${F}" ] || fail "a change put back still counted"

# Esc at the question goes back to Options with it still staged, and Apply then keeps it.
start
walk --key-script "${IN} left 5 ${OUT} esc 5 esc 5 enter 5 esc 5"
grep -q '"music_volume": 95' "${F}" || fail "Esc at the question lost the change"

# A value it can't read is no trouble, and stays until it's changed.
start '{"music_volume": "loud", "stereo": ""}'
walk --key-script "${IN} ${OUT} esc 5"
grep -q '"music_volume": "loud"' "${F}" || fail "a bad value went with nothing changed"
walk --key-script "${IN} right 5 ${OUT} enter 5 esc 5"
grep -q '"music_volume": 5' "${F}" || fail "a bad value couldn't be moved on from"

# A folder that can't be written: the game goes on, and the screen says so.
start
walk --key-script "${IN} left 5 ${OUT} enter 5"
good="$(tail -1 "${T}/pages")"
rm -rf "${XDG_CONFIG_HOME}"
: > "${XDG_CONFIG_HOME}"
walk --key-script "${IN} left 5 ${OUT} enter 5"
[ "$(tail -1 "${T}/pages")" != "${good}" ] || fail "nothing said the file couldn't be written"
rm -f "${XDG_CONFIG_HOME}"

# Remapping: Options, Controls, Keyboard. Left's first slot takes J, Right's second is emptied, and Jump swaps with Down.
KEYS="10 esc 5 down 5 enter 5 down 5 down 5 down 5 enter 5 enter 5"
start
walk --key-script "${KEYS} enter 5 j 5 down 5 right 5 delete 5 down 5 enter 5 down 5 esc 5 esc 5 esc 5 enter 5 esc 5"
grep -q '"key_left": "J,L"' "${F}" || fail "the key wasn't taken"
grep -q '"key_right": "Right"' "${F}" || fail "the second slot wasn't emptied"
grep -q '"key_up": "Down,Q"' "${F}" && grep -q '"key_down": "Up,A"' "${F}" || fail "the keys didn't swap"
# Esc gives up a capture, and so does time.
start
walk --key-script "${KEYS} enter 5 esc 5 enter 400 j 5 esc 5 esc 5 esc 5 esc 5"
[ ! -e "${F}" ] || fail "a capture given up changed something"
# Reset puts them back, by the same question.
start '{"key_left": "J"}'
walk --key-script "${KEYS} up 5 up 5 enter 5 esc 5 esc 5 esc 5 enter 5 esc 5"
grep -q '"key_left": "Left,L"' "${F}" || fail "Reset didn't put the key back"

# --no-config neither reads nor writes.
start '{"music_volume": 50}'
walk --no-config --key-script "${IN} left 5 ${OUT} enter 5 esc 5"
grep -q '"music_volume": 50' "${F}" || fail "--no-config wrote the file"

# --save-config writes what the flags say, and keeps the rest.
start '{"music_volume": 50}'
walk --save-config --cheats on --year 1993 --key-script "5"
grep -q '"cheats": "on"' "${F}" && grep -q '"year": 1993' "${F}" && grep -q '"music_volume": 50' "${F}" || fail "--save-config"
# --profile is the run's alone: the picture is the one those settings give, and the file keeps its own, whatever else is applied.
OWN='{"aspect": "widescreen", "enhanced": true, "hd_profile": "omniscale", "music_volume": 50, "render_scale": 3}'
ON="40 +right 60 -right 5"
look() { to="${T}/$1"; start "$2"; shift 2; walk "$@" --last-shot "${to}" --key-script "${ON}"; }
look own "${OWN}"
look classic '{"enhanced": false}'
look enhanced '{"aspect": "widescreen", "enhanced": true, "hd_profile": "xbrf", "render_scale": 2}'
look dos "${OWN}" --profile dos
grep -qxF "${OWN}" "${F}" || fail "--profile wrote the file"
look hd "${OWN}" --profile hd
look bare "${OWN}" --no-config --profile hd
cmp -s "${T}/dos" "${T}/classic" || fail "--profile dos isn't Classic"
cmp -s "${T}/hd" "${T}/enhanced" || fail "--profile hd isn't Enhanced as a first run has it"
cmp -s "${T}/bare" "${T}/enhanced" || fail "--profile does nothing with --no-config"
! cmp -s "${T}/own" "${T}/classic" && ! cmp -s "${T}/own" "${T}/enhanced" || fail "the looks compared are the same"
start "${OWN}"
walk --profile dos --key-script "${IN} left 5 ${OUT} enter 5 esc 5"
for want in '"music_volume": 45' '"enhanced": true' '"aspect": "widescreen"' '"render_scale": 3' '"hd_profile": "omniscale"'; do grep -q "${want}" "${F}" || fail "Apply under --profile: no ${want}"; done
# Kept only by --save-config, as any flag that's a setting.
walk --save-config --profile dos --key-script "5"
grep -q '"enhanced": false' "${F}" && grep -q '"aspect": "keep"' "${F}" && grep -q '"music_volume": 45' "${F}" || fail "--save-config didn't keep the profile"
"${BIN}" --game-dir "${GAME}" --profile dos-handheld --key-script "5" --replay-hashes "${T}/pages" 2>/dev/null
[ $? = 2 ] || fail "a profile there isn't was taken"
# The pad's layout is the settings it writes: Nintendo's five, and they read back as it. Options, Controls, Gamepad, the first row.
PAD="10 esc 5 down 5 enter 5 down 5 down 5 down 5 enter 5 down 5 enter 5"
start
walk --key-script "${PAD} right 5 esc 5 esc 5 esc 5 enter 5 esc 5"
for want in '"pad_jump": "b"' '"pad_attack": "a"' '"pad_confirm": "b"' '"pad_back": "a"'; do grep -q "${want}" "${F}" || fail "the Nintendo layout didn't write ${want}"; done
! grep -q 'pad_layout' "${F}" || fail "the layout was written as a setting of its own"
# Custom isn't something to pick: from Nintendo, right again changes nothing more.
start
walk --key-script "${PAD} right 5 right 5 esc 5 esc 5 esc 5 enter 5 esc 5"
grep -q '"pad_jump": "b"' "${F}" || fail "picking Custom changed the buttons"
# And Reset puts the defaults back, which is nothing to write over a fresh file's.
start '{"pad_jump": "b", "pad_attack": "a", "pad_confirm": "b", "pad_back": "a"}'
walk --key-script "${PAD} down 5 down 5 down 5 down 5 down 5 enter 5 esc 5 esc 5 esc 5 enter 5 esc 5"
grep -q '"pad_jump": "a"' "${F}" || fail "Reset didn't put jump back"
grep -q '"pad_back": "b"' "${F}" || fail "Reset didn't put back back"
echo "menu_settings: OK"
