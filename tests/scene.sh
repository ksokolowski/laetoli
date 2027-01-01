#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
# Each level page drawn back from its scene is the page: the demo, the walks to each fight, a walk on level 9, whose chains are pixels, and warps through levels. Skips (77) with no game files.
#
#   scene.sh BINARY WALKS_DIR
set -u
GAME="${LAETOLI_GAME_DATA:-}"
[ -f "${GAME}/PRE2.SQZ" ] || { echo "scene: SKIP, no game files"; exit 77; }
BIN="$1"; WALKS="$2"
T="$(mktemp -d "${TMPDIR:-/tmp}/scene.XXXXXX")"
trap 'rm -rf "${T}"' EXIT
# The walks run at once, each in its own settings; a failure leaves a note, read when they've all ended.
check() {
    name="$1"; least="$2"; shift 2
    (
        export XDG_CONFIG_HOME="${T}/${name}.config"
        said="${T}/${name}.said"
        "${BIN}" --game-dir "${GAME}" "$@" --replay-hashes "${T}/${name}.pages" --scene-check 2> "${said}" || { echo "scene: FAIL, ${name}: $(tail -1 "${said}")" > "${T}/${name}.fail"; exit 0; }
        pages="$(sed -n 's/^scene: \([0-9]*\) pages.*/\1/p' "${said}")"
        [ "${pages:-0}" -ge "${least}" ] || echo "scene: FAIL, ${name}: only ${pages:-0} pages checked" > "${T}/${name}.fail"
    ) &
}
check demo 2800 --play demo --key-script "3500 -f12"
check boss3 1700 --level 3 --play level --checkpoint 0xd80,0x2f0 --key-script "$(cat "${WALKS}/boss3.txt")"
check boss9 1700 --level 9 --play level --checkpoint 0x800,0xf0 --key-script "$(cat "${WALKS}/boss9.txt")"
check tree 2000 --level 6 --play level --checkpoint 0xf0,0x7e0 --key-script "$(cat "${WALKS}/tree.txt")"
check castle 1300 --level 10 --play level --key-script "40 +right 600 -right 20 +left 200 -left 5 +right 30 space 30 up 40 -right 300 -f12"
check chains 650 --level 9 --play level --key-script "40 +right 600 -right 20 -f12"
# Warps on through five levels: what's kept from one level's pictures must still be right on the next.
check warps 1500 --level 1 --play level --cheats on --key-script "30 +right 300 -right 5 f7 5 down 5 down 5 down 5 down 5 down 5 right 5 enter 30 +right 300 -right 5 f7 5 down 5 down 5 down 5 down 5 down 5 right 5 enter 30 +right 300 -right 5 f7 5 down 5 down 5 down 5 down 5 down 5 right 5 enter 30 +right 300 -right 5 f7 5 down 5 down 5 down 5 down 5 down 5 right 5 enter 30 +right 300 -right 5 f7 5 down 5 down 5 down 5 down 5 down 5 right 5 enter 30 +right 300 -right 20 -f12"
wait
if ls "${T}"/*.fail > /dev/null 2>&1; then
    cat "${T}"/*.fail
    exit 1
fi
echo "scene: OK"
