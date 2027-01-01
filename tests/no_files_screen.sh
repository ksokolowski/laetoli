#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
# With no game files and no message box, as on a handheld, the page that says so is drawn: Olduvai's. Needs no game files.
#
#   no_files_screen.sh BINARY
set -u
BIN="$1"
T="$(mktemp -d "${TMPDIR:-/tmp}/no_files_screen.XXXXXX")"
trap 'rm -rf "${T}"' EXIT
fail() { echo "no_files_screen: FAIL, $1"; exit 1; }
mkdir -p "${T}/game"
cd "${T}" || exit 1
env XDG_CONFIG_HOME="${T}/config" LAETOLI_NO_SEARCH=1 LAETOLI_FORCE_GUI=1 LAETOLI_FIRSTRUN_ANSWER=nobox LAETOLI_NOFILES_SHOT="${T}/page.png" \
    "${BIN}" --game-dir ./game -f 2> "${T}/said" && fail "it played with no files"
[ -s "${T}/page.png" ] || fail "the page wasn't drawn"
[ "$(head -c 8 "${T}/page.png" | od -An -tx1 | tr -d ' \n')" = 89504e470d0a1a0a ] || fail "the page isn't a PNG"
grep -q 'own copy' "${T}/said" || fail "stderr didn't say it too"
[ ! -e "${T}/config/laetoli/play.json" ] || fail "it wrote settings for nothing"
echo "no_files_screen: OK"
