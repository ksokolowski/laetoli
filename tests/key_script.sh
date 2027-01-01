#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
# A walk by keys, headless, to the same pages each time: for what only keys reach, such as menus. Skips (77) with no game files.
#
#   key_script.sh BINARY WALK_FILE_OR_WORDS GOLDEN_SHA MODE...
set -u
. "$(dirname "$0")/sha256.sh"
GAME="${LAETOLI_GAME_DATA:-}"
[ -f "${GAME}/PRE2.SQZ" ] || { echo "key_script: SKIP, no game files"; exit 77; }
BIN="$1"; WALK="$2"; SHA="$3"
shift 3
[ ! -f "${WALK}" ] || WALK="$(cat "${WALK}")"
T="$(mktemp -d "${TMPDIR:-/tmp}/walk.XXXXXX")"
trap 'rm -rf "${T}"' EXIT
export XDG_CONFIG_HOME="${T}/config"  # a walk can press Apply
"${BIN}" --game-dir "${GAME}" "$@" --key-script "${WALK}" --replay-hashes "${T}/pages" || { echo "key_script: FAIL, it didn't finish"; exit 1; }
got="$(sha256 "${T}/pages")"
[ -f "${SHA}" ] && [ "${got}" = "$(cat "${SHA}")" ] || { echo "key_script: FAIL, other pages: ${got}"; exit 1; }
