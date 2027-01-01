#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
# The report key writes its three files, with no window or sound device to speak of. Skips (77) with no game files.
#
#   report.sh BINARY
set -u
GAME="${LAETOLI_GAME_DATA:-}"
[ -f "${GAME}/PRE2.SQZ" ] || { echo "report: SKIP, no game files"; exit 77; }
T="$(mktemp -d "${TMPDIR:-/tmp}/report.XXXXXX")"
trap 'rm -rf "${T}"' EXIT
XDG_CONFIG_HOME="${T}/config" XDG_DATA_HOME="${T}" SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=nosuch "$1" --game-dir "${GAME}" --level 3 --play level --key-script "30 f5 5 right 5 down 5 right 5 down 5 enter 5 h i enter t h e r e backspace tab enter 5 down 5 enter 20 enter 60 -f12" 2> "${T}/said" || { echo "report: FAIL, it didn't finish"; exit 1; }
[ "$(grep -c '^no sound:' "${T}/said")" = 1 ] || { echo "report: FAIL, no one message about the sound"; exit 1; }
D="$(ls -d "${T}"/laetoli/reports/*_level3 2>/dev/null)"
[ -f "${D}/report.md" ] && [ -f "${D}/keys.jsonl" ] && [ -f "${D}/screen.png" ] || { echo "report: FAIL, not its three files"; exit 1; }
[ "$(head -c 4 "${D}/screen.png" | od -An -tx1 | tr -d ' \n')" = "89504e47" ] || { echo "report: FAIL, not a PNG"; exit 1; }
grep -q '^- laetoli [0-9]' "${D}/report.md" || { echo "report: FAIL, no version"; exit 1; }
grep -q '^- Level 3,' "${D}/report.md" || { echo "report: FAIL, not this level"; exit 1; }
grep -q '^- Tag: collision' "${D}/report.md" || { echo "report: FAIL, no tag"; exit 1; }
grep -q '^- Happens: every' "${D}/report.md" || { echo "report: FAIL, not how often"; exit 1; }
[ "$(sed -n '/^## Notes$/,$p' "${D}/report.md" | tr '\n' '|')" = '## Notes||```text|hi|ther|```|' ] || { echo "report: FAIL, not the notes typed, on their lines"; exit 1; }
if grep -q '"code":117' "${D}/keys.jsonl"; then echo "report: FAIL, the report key was kept"; exit 1; fi
