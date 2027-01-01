#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
# A run recorded with the wider spawn keeps its view when played again, so another window plays the same game, and the log keeps
# the setting and each page's view. Skips (77) with no game files.
#
#   spawn_replay.sh BINARY KEYS
set -u
GAME="${LAETOLI_GAME_DATA:-}"
[ -f "${GAME}/PRE2.SQZ" ] || { echo "spawn_replay: SKIP, no game files"; exit 77; }
BIN="$1"; KEYS="$2"
T="$(mktemp -d "${TMPDIR:-/tmp}/spawn_replay.XXXXXX")"
trap 'rm -rf "${T}"' EXIT

# The same keys, as a run with the wider spawn: every pass shows the picture's extra.
sed '1s/"spawn":0/"spawn":1/' "${KEYS}" > "${T}/wide.jsonl"
last="$(awk -F'[:,}]' '/"step"/{ if ($2 + 0 > m) m = $2 + 0 } END { print m + 60 }' "${KEYS}")"
awk -v n="${last}" 'BEGIN { for (i = 0; i <= n; ++i) printf "{\"page\":%d,\"left\":10,\"right\":10,\"up\":6,\"down\":6}\n", i }' >> "${T}/wide.jsonl"
# The four runs at once, each in its own settings: each reads only the keys. A run that doesn't finish leaves a note, read when
# they've all ended.
run() {
    name="$1"; shift
    XDG_CONFIG_HOME="${T}/${name}.config" "${BIN}" --game-dir "${GAME}" "$@" > "${T}/${name}.said" 2>&1 || echo "${name}" > "${T}/${name}.fail"
}
run game --replay "${KEYS}" --replay-hashes "${T}/game" &
run wide --replay "${T}/wide.jsonl" --replay-hashes "${T}/wide" &
# What the margin shows of the game's sprites is the picture's alone: every page still drawn back from its scene, and its layers.
run scene --replay "${T}/wide.jsonl" --replay-hashes "${T}/checked" --scene-check &
# Played again, it gives the wider run's pages and records the view it was given.
run again --replay "${T}/wide.jsonl" --replay-hashes "${T}/again" --record "${T}/again.jsonl" &
wait
[ -f "${T}/game.fail" ] && { echo "spawn_replay: FAIL, the game's own run didn't finish"; exit 1; }
[ -f "${T}/wide.fail" ] && { echo "spawn_replay: FAIL, the wider run didn't finish"; exit 1; }
[ -f "${T}/scene.fail" ] && { echo "spawn_replay: FAIL, the scene check didn't finish"; exit 1; }
[ -f "${T}/again.fail" ] && { echo "spawn_replay: FAIL, the replay didn't finish"; exit 1; }
cmp -s "${T}/game" "${T}/wide" && { echo "spawn_replay: FAIL, the wider spawn changed no page"; exit 1; }
grep -q "^scene: [0-9]* pages, 0 differ" "${T}/scene.said" && grep -q "^layers: 0 differ" "${T}/scene.said" || { echo "spawn_replay: FAIL, a wider page isn't its scene"; cat "${T}/scene.said"; exit 1; }
cmp -s "${T}/wide" "${T}/again" || { echo "spawn_replay: FAIL, a replay of the wider run differs"; exit 1; }
cmp -s "${T}/wide.jsonl" "${T}/again.jsonl" || { echo "spawn_replay: FAIL, the setting or a page's view wasn't kept"; exit 1; }
echo "spawn_replay: OK"
