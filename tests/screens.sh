#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
# The screens before a level must stay as they are. These same lines were held to the original's own card (docs/METHOD.md), so a hash of them is
# that comparison, with no capture and no emulator. Skips (77) with no game files.
#
#   screens.sh BINARY GOLDEN [KEYS]
set -u
. "$(dirname "$0")/sha256.sh"
GAME="${LAETOLI_GAME_DATA:-}"
[ -f "${GAME}/PRE2.SQZ" ] || { echo "screens: SKIP, no game files"; exit 77; }
OUT="$(mktemp "${TMPDIR:-/tmp}/screens.XXXXXX")"
trap 'rm -f "${OUT}"' EXIT
if [ -n "${3:-}" ]; then
    "$1" --game-dir "${GAME}" --screens-trace "${OUT}" --screens-keys "$3" || { echo "screens: FAIL, it didn't finish"; exit 1; }
else
    "$1" --game-dir "${GAME}" --screens-trace "${OUT}" || { echo "screens: FAIL, it didn't finish"; exit 1; }
fi
GOT="$(sha256 "${OUT}")"
if [ "${GOT}" != "$(cat "$2")" ]; then
    echo "screens: FAIL, not the same run"
    echo "  this run: ${GOT}"
    echo "  golden:   $(cat "$2")"
    exit 1
fi
