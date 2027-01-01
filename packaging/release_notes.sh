#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
# A release page's text, on stdout: the CHANGELOG's section for the version, then what every release says. GitHub breaks a line there
# at each newline, so a wrapped paragraph or list item is joined into one line; and a relative link would point nowhere, so each is
# made absolute at the tag.
#
#   release_notes.sh <version> <owner/repo>
set -eu
[ $# = 2 ] || { echo "release_notes: needs a version and owner/repo" >&2; exit 2; }
VER="$1" REPO="$2"
export VER REPO
cd "$(dirname "$0")/.."
section="$(awk '$0 ~ "^## " ENVIRON["VER"] "[ ,]" { f = 1; next } /^## / { f = 0 } f' CHANGELOG.md)"
[ -n "${section}" ] || { echo "release_notes: CHANGELOG.md has no section for ${VER}" >&2; exit 1; }
{
    printf '%s\n' "${section}"
    cat <<'NOTES'

---

**You need your own copy of the game's files**, for example
[*Prehistorik 1+2* on GOG.com](https://www.gog.com/game/prehistorik_12). Laetoli ships no game content.

**Downloads:** Windows (zip), macOS (dmg, Apple silicon and Intel), Linux (AppImage), and the handhelds' zip for
PortMaster. The downloads aren't signed: how to open them, and how to check them against `SHA256SUMS.txt`, is in
[SIGNING.md](SIGNING.md).

Laetoli is GPL-3.0-or-later, its downloads included; this release's source is the *Source code* archive below. The
parts it includes and their licences are in `licenses/` inside each download.
NOTES
} | awk '
    function flush() { if (held != "") print held; held = "" }
    /^[ \t]*$/ { flush(); print ""; next }
    /^(#|\||---)/ { flush(); print; next }
    /^[ \t]*([-*]|[0-9]+\.)[ \t]/ { flush(); held = $0; next }
    held == "" { held = $0; next }
    { sub(/^[ \t]+/, ""); held = held " " $0 }
    END { flush() }' \
    | perl -pe 's{\]\((?![a-z][a-z0-9+.-]*:|#)([^)]+)\)}{](https://github.com/$ENV{REPO}/blob/v$ENV{VER}/$1)}g'
