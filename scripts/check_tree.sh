#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
# Content policy: no game files, no program tables, no disassembly text, and the source doesn't name the game.
set -eu
git rev-parse --is-inside-work-tree >/dev/null 2>&1 || { echo "check_tree: not a git repository" >&2; exit 2; }
fail=0

if git ls-files | rg -i '\.(sqz|trk|fli|exe|com|bat)$'; then
    echo "check_tree: game files must never be tracked." >&2; fail=1
fi
# The one exception to no game content: a few of the engine's own frames, as assets/screenshots/README.md says. The app's icon is
# the project's own art, not the game's, in assets/icon/ under one name.
if git ls-files | rg -i '\.(png|jpg|jpeg|gif|bmp|ico|icns|mp4|wav|ogg)$' | rg -v '^assets/screenshots/[a-z0-9-]+\.png$' \
    | rg -v '^assets/icon/laetoli(-[0-9]+)?\.(png|ico|icns)$'; then
    echo "check_tree: images only as PNG screenshots in assets/screenshots/, named in lower case with hyphens, and the icon as assets/icon/laetoli*; no audio." >&2; fail=1
fi
shots=$(git ls-files 'assets/screenshots/*.png' | wc -l)
if [ "${shots}" -gt 16 ]; then
    echo "check_tree: assets/screenshots holds ${shots} files, past the curated 16." >&2; fail=1
fi
big=$(git ls-files -z | xargs -0 -I{} sh -c '[ -f "{}" ] && [ "$(wc -c < "{}")" -gt 300000 ] && echo "{}" || true' | rg -v '^(LICENSE$|third_party/)' || true)
if [ -n "${big}" ]; then
    echo "check_tree: file too large to be source: ${big}" >&2; fail=1
fi
if rg -qi 'prehistorik' src tests; then
    echo "check_tree: the source doesn't name the game:" >&2
    rg -li 'prehistorik' src tests >&2; fail=1
fi
if rg -qi 'Co-Authored-By: .*Claude|Generated with.*Claude' -g '!scripts/**' .; then
    echo "check_tree: AI-attribution text in tracked files." >&2; fail=1
fi
missing=$(git ls-files '*.cpp' '*.hpp' '*.sh' '*.py' 'CMakeLists.txt' | rg -v '^third_party/' \
    | xargs rg --files-without-match 'SPDX-License-Identifier:' || true)
if [ -n "${missing}" ]; then
    echo "check_tree: missing the SPDX header:" >&2; echo "${missing}" >&2; fail=1
fi
# Cite an offset and describe it in prose: never the instruction itself.
mnem='(mov|xor|and|or|add|sub|adc|sbb|cmp|test|inc|dec|neg|not|shl|shr|sar|rol|ror|mul|div|lea|les|lds|push|pop|call|ret|retf|jmp|j[a-z]{1,3}|loop|rep[a-z]*|stos[bw]?|lods[bw]?|movs[bw]?|xchg|out|in)'
disasm=$(rg -n "(//|\`).*\b$mnem +((al|ah|ax|bx|cx|dx|si|di|bp|sp|es|ds|byte|word)\b|\[)|\b(word|byte|dword) ptr\b" src tests || true)
if [ -n "${disasm}" ]; then
    echo "check_tree: disassembly text in a comment:" >&2; echo "${disasm}" >&2; fail=1
fi
[ "${fail}" -ne 0 ] || echo "check_tree: OK"
exit "${fail}"
