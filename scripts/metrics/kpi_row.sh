#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
# The code's KPIs, measured, on Olduvai's lesson that a table typed by hand goes stale. scripts/kpi.txt holds the last figures: --check fails
# if they differ, so each commit that moves one shows it in its diff, for better or worse.
#
#   kpi_row.sh            print them
#   kpi_row.sh --check    fail if scripts/kpi.txt differs
#   kpi_row.sh --update   write scripts/kpi.txt
#
# WHERE THIS IS WRONG. Raw places counts lines in src/systems and src/app with a 4-digit hex number, which holds masks and speeds as well as
# addresses: it's for its direction, not its size. Coverage isn't here, as it runs the suite: scripts/metrics/coverage_layers.sh.
set -eu
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
cd "${ROOT}"
TIDY="$(command -v clang-tidy 2>/dev/null || echo "${HOME}/.local/bin/clang-tidy")"
SDK="$(xcrun --show-sdk-path 2>/dev/null || true)"
measure() {
    files=$(git ls-files 'src/*.cpp')
    # shellcheck disable=SC2086
    worst=$(printf '%s\n' ${files} | xargs -P 8 -n 4 "${TIDY}" -p build/release --quiet ${SDK:+--extra-arg=-isysroot"${SDK}"} \
        --checks='-*,readability-function-cognitive-complexity' \
        --config="{CheckOptions:[{key: readability-function-cognitive-complexity.Threshold, value: '15'}]}" 2>/dev/null |
        sed -n "s/.*warning: function '\([^']*\)' has cognitive complexity of \([0-9]*\).*/\2 \1/p" | sort -u | sort -k1,1rn -k2 | awk 'NR==1{w=$1" "$2} {n++} END {print w, n+0}')
    echo "cognitive complexity, worst: $(echo "${worst}" | cut -d' ' -f1,2)"
    echo "functions over 15: $(echo "${worst}" | cut -d' ' -f3)"
    echo "comment ratio: $(python3 scripts/metrics/comment_rot.py | sed -n 's/.*(ratio \([0-9.]*\)).*/\1/p' | head -1)"
    echo "largest file: $(git ls-files 'src/*.cpp' 'src/*.hpp' | xargs wc -l | sed '$d' | sort -rn | awk 'NR==1{print $1, $2}')"
    echo "main.cpp lines: $(wc -l < src/app/main.cpp | tr -d ' ')"
    echo "raw places: $(rg -c '0x[0-9a-f]{4}\b' src/systems src/app | awk -F: '{s+=$2} END {print s+0}')"
    echo "$(python3 scripts/metrics/coupling.py | sed -n 's/^files=\([0-9]*\) *include edges=\([0-9]*\) *avg fan-out=\([0-9.]*\).*/files \1, include edges \2, average fan-out \3/p')"
    echo "highest includes: $(python3 scripts/metrics/coupling.py | awk '/Heaviest dependents/{getline; getline; print $1, $4; exit}')"
    echo "$(python3 scripts/metrics/cbo.py | sed -n 's/^types=\([0-9]*\) *mean CBO=\([0-9.]*\) *median=\([0-9]*\) *p90=\([0-9]*\) *max=\([0-9]*\).*/types \1, mean CBO \2, max \5/p')"
}
case "${1:-}" in
    --update) measure > scripts/kpi.txt; cat scripts/kpi.txt ;;
    --check)
        measure > "${TMPDIR:-/tmp}/kpi.$$"
        if ! diff scripts/kpi.txt "${TMPDIR:-/tmp}/kpi.$$"; then
            rm -f "${TMPDIR:-/tmp}/kpi.$$"
            echo "kpi_row: FAIL, the figures moved: scripts/metrics/kpi_row.sh --update, and commit the change with its reason"
            exit 1
        fi
        rm -f "${TMPDIR:-/tmp}/kpi.$$"
        echo "kpi_row: OK" ;;
    *) measure ;;
esac
