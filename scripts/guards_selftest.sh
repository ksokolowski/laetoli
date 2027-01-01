#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
# Plants each violation in a temp copy of the tree and requires gate_local.sh to fail, naming the guard. A guard
# that can't fail is no guard. Then it requires a pass on the untouched copy.
set -u
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
export LAETOLI_GAME_DATA="${LAETOLI_GAME_DATA:-${ROOT}/game_data}"
WORK="$(mktemp -d)"
trap 'rm -rf "${WORK}"' EXIT
fails=0

H='// SPDX-License-Identifier: GPL-3.0-or-later'

fresh() {
    rm -rf "${WORK}/t"; mkdir -p "${WORK}/t"
    ( cd "${ROOT}" && git ls-files -co --exclude-standard | tar cf - -T - ) | tar xf - -C "${WORK}/t"
    cd "${WORK}/t" || exit 2
    git init -q && git add -A && git -c user.name=t -c user.email=t@t commit -qm base --no-verify
}

# expect_fail <name> <text the gate must print> <gate mode>; the tree is already planted.
expect_fail() {
    git add -A && git -c user.name=t -c user.email=t@t commit -qm planted --no-verify
    if out="$(sh scripts/gate_local.sh "$3" 2>&1)"; then
        echo "FAIL $1: the gate passed"; fails=$((fails + 1)); return
    fi
    case "${out}" in
        *"$2"*) echo "ok   $1: failed, naming $2" ;;
        *) echo "FAIL $1: failed without naming $2"; echo "${out}" | tail -5; fails=$((fails + 1)) ;;
    esac
}

fresh; printf '%s\n#include <SDL.h>\n' "$H" > src/systems/planted.hpp
expect_fail "SDL in systems" check_layers --lints
fresh; printf '%s\n#include "systems/planted.hpp"\n' "$H" > src/core/planted.hpp; printf '%s\n' "$H" > src/systems/planted.hpp
expect_fail "core including systems" check_layers --lints
fresh; { printf '%s\nint planted(int a) {\n' "$H"; i=0; while [ $i -lt 300 ]; do printf '    a += %d;\n' $i; i=$((i + 1)); done; printf '    return a;\n}\n'; } > src/core/planted.cpp
sed -i.bak 's|^set(CORE_SOURCES|set(CORE_SOURCES src/core/planted.cpp|' CMakeLists.txt; rm -f CMakeLists.txt.bak
expect_fail "a 300-line function" complexity_ratchet --lints
fresh; printf '%s\nint planted(int level) { if (level == 3) return 1; return 0; }\n' "$H" > src/systems/planted.cpp
expect_fail "level == N" check_no_level_compare --lints
fresh; { printf '%s\n' "$H"; i=0; while [ $i -lt 700 ]; do printf '// %d\n' $i; i=$((i + 1)); done; } > src/core/planted.hpp
expect_fail "a file over the limit" check_sizes --lints
fresh; printf '%s\nint planted(const int& data) { return data.byte(0x2d8a) == 3; }\n' "$H" > src/systems/planted.cpp
expect_fail "the level's number read raw" check_no_level_compare --lints
fresh; printf '%s\n// Fixed on 2026-10-30.\nint planted_note();\n' "$H" > src/core/planted.hpp
expect_fail "a comment with a date" comment_rot --lints
fresh; { printf '%s\n' "$H"; i=0; while [ $i -lt 40 ]; do printf 'int planted_%d = %d;\n' $i $i; i=$((i + 1)); done; } > src/core/planted_a.hpp; cp src/core/planted_a.hpp src/core/planted_b.hpp
expect_fail "a pasted 40-line block" clones --lints
fresh; sed -i.bak 's|^project(laetoli VERSION [0-9.]*|project(laetoli VERSION 9.9.9|' CMakeLists.txt; rm -f CMakeLists.txt.bak
expect_fail "a version the CHANGELOG doesn't describe" check_version --lints
fresh; printf 'x' > PLANTED.SQZ
expect_fail "a game file" check_tree --lints
fresh; printf 'x' > assets/planted.png
expect_fail "an image outside the screenshots" "PNG screenshots" --lints
fresh; printf 'x' > assets/icon/planted.png
expect_fail "an image in the icon's folder not named as the icon" "PNG screenshots" --lints
fresh; printf 'x' > assets/planted.ico
expect_fail "an icon file outside the icon's folder" "PNG screenshots" --lints
fresh; i=0; while [ $i -lt 17 ]; do printf 'x' > "assets/screenshots/planted-$i.png"; i=$((i + 1)); done
expect_fail "a 17th screenshot" "curated 16" --lints
fresh; printf '%s\n// mov ax, bx is what happens here.\nint planted_note();\n' "$H" > src/core/planted.hpp
expect_fail "disassembly in a comment" "disassembly text" --lints
fresh; printf '#!/bin/sh\n# SPDX-License-Identifier: GPL-3.0-or-later\nif [ "$x" = 1 ; then echo no; fi\n' > scripts/planted.sh
expect_fail "a broken shell script" shellcheck --lints
fresh; printf '# SPDX-License-Identifier: GPL-3.0-or-later\nplanted() { :; }\n' > packaging/planted.sh
expect_fail "a packaging script that names no shell" shellcheck --lints
fresh; printf '%s\n// Prehistorik is the game.\nint planted_note();\n' "$H" > src/core/planted.hpp
expect_fail "the game's name in source" "doesn't name the game" --lints
fresh; printf 'x' > src/core/not_added.cpp
if out="$(sh scripts/gate_local.sh --lints 2>&1)"; then echo "FAIL an untracked file: the gate passed"; fails=$((fails + 1)); else
    case "${out}" in *untracked*) echo "ok   an untracked file: failed, naming untracked" ;; *) echo "FAIL an untracked file"; fails=$((fails + 1)) ;; esac
fi
fresh; cat >> tests/CMakeLists.txt <<'C'
add_test(NAME planted_skip COMMAND sh -c "exit 77")
set_tests_properties(planted_skip PROPERTIES SKIP_RETURN_CODE 77 LABELS assets)
C
expect_fail "a skipped asset test" ctest_audit --release

# The export's check, where it's present: it's left out of the export it checks.
export_fail() {
    git add -A && git -c user.name=t -c user.email=t@t commit -qm planted --no-verify
    if out="$(sh scripts/check_export.sh 2>&1)"; then
        echo "FAIL $1: check_export passed"; fails=$((fails + 1)); return
    fi
    case "${out}" in
        *"$2"*) echo "ok   $1: check_export failed, naming $2" ;;
        *) echo "FAIL $1: check_export failed without naming $2"; echo "${out}" | tail -5; fails=$((fails + 1)) ;;
    esac
}
if [ -f "${ROOT}/scripts/check_export.sh" ]; then
    fresh; printf 'The handheld is at 192.%s.0.170.\n' 168 > docs/notes.md
    export_fail "a private address in a document" docs/notes.md
    fresh; sed -i.bak '/^CLAUDE\.md export-ignore$/d' .gitattributes; rm -f .gitattributes.bak
    export_fail "the agents' file no longer left out" CLAUDE.md
fi

fresh
if sh scripts/gate_local.sh --release > "${WORK}/clean.log" 2>&1; then
    echo "ok   the untouched tree passes"
else
    echo "FAIL the untouched tree"; tail -20 "${WORK}/clean.log"; fails=$((fails + 1))
fi

if [ "${fails}" -ne 0 ]; then echo "guards selftest: FAIL, ${fails}"; exit 1; fi
echo "guards selftest: OK"
