#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
# The gate. On a machine with the game files, a skipped asset test fails: a skip means the check ran nowhere.
#
#   gate_local.sh            lints, then release, asan and, where the compiler is clang, gcc lanes
#   gate_local.sh --release  lints and the release lane
#   gate_local.sh --lints    lints only
set -u
exec < /dev/null   # no guard may wait on input: rg with no path reads stdin
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
LANES="release asan gcc"
case "${1:-}" in
    --release) LANES="release" ;;
    --lints) LANES="" ;;
    "") ;;
    *) echo "gate_local: unknown argument '$1'" >&2; exit 2 ;;
esac
cd "${ROOT}" || exit 2
DATA="${LAETOLI_GAME_DATA:-${ROOT}/game_data}"
if [ ! -f "${DATA}/PRE2.SQZ" ]; then
    echo "gate_local: FAIL, no game files at ${DATA}"; exit 1
fi
export LAETOLI_GAME_DATA="${DATA}"
# The 1995 CD's copy, where it is: held to GOG's, and played by every test.
CD_DATA="${LAETOLI_CD_DATA:-${ROOT}/game_data_cd}"
if [ -f "${CD_DATA}/PRE2.SQZ" ]; then export LAETOLI_CD_DATA="${CD_DATA}"; else CD_DATA=""; fi

step() { "$@" || { echo "gate_local: FAILED at $*" >&2; exit 1; }; }

command -v rg > /dev/null || { echo "gate_local: FAIL, the guards need ripgrep"; exit 1; }
command -v shellcheck > /dev/null || { echo "gate_local: FAIL, the guards need shellcheck"; exit 1; }
# The guards read git's list of files, so a new file they can't see would pass unread.
untracked="$(git ls-files -o --exclude-standard)"
if [ -n "${untracked}" ]; then
    echo "gate_local: FAIL, untracked files the guards can't see (git add them): ${untracked}"; exit 1
fi
step shellcheck -S error scripts/*.sh packaging/*.sh
step sh scripts/check_tree.sh
step sh scripts/check_version.sh
step sh scripts/check_layers.sh
step sh scripts/check_commit_range.sh HEAD
step sh scripts/check_no_level_compare.sh
step python3 -I scripts/check_frame_loop.py
step python3 -I scripts/check_metrics.py
step cmake --preset release > /dev/null
# Unlike the first game's, no skip for a missing clang-tidy: a guard that can't run has failed.
step sh scripts/check_tidy.sh --ratchet
step sh scripts/check_sizes.sh
step sh scripts/metrics/kpi_row.sh --check
step sh scripts/check_tidy.sh --all

JOBS="$(getconf _NPROCESSORS_ONLN)"
# CI builds with g++ and its library, which want headers clang's let pass (std::memcpy without <cstring>). Where the compiler is
# clang, as on a Mac, the gcc lane builds and tests with the newest g++ found; where it's g++ already, release is that lane.
case " ${LANES} " in
*" gcc "*)
    if c++ --version 2>/dev/null | grep -q clang; then
        LAETOLI_GXX="$(for d in $(echo "${PATH}" | tr ':' ' '); do ls "${d}"/g++-[0-9]* 2>/dev/null; done | awk -F- '{ print $NF, $0 }' | sort -n | tail -1 | cut -d' ' -f2-)"
        [ -n "${LAETOLI_GXX}" ] || { echo "gate_local: FAIL, no g++-N on PATH for the gcc lane (brew install gcc)"; exit 1; }
        LAETOLI_GCC="$(dirname "${LAETOLI_GXX}")/gcc-${LAETOLI_GXX##*-}"
        export LAETOLI_GXX LAETOLI_GCC
    else
        LANES="$(echo "${LANES}" | sed 's/ *gcc//')"
    fi
    ;;
esac
for lane in ${LANES}; do
    step cmake --preset "${lane}" -DLAETOLI_WERROR=ON > /dev/null
    # Quiet when it works. When it doesn't, its errors reach the reader.
    if ! cmake --build --preset "${lane}" --parallel "${JOBS}" --target all tests tools > "${ROOT}/build/last_build.log" 2>&1; then
        rg 'error:|FAILED:' "${ROOT}/build/last_build.log" | head -10
        echo "gate_local: FAILED at the build, lane ${lane}"
        exit 1
    fi
    step sh scripts/ctest_audit.sh "${lane}" -j "${JOBS}"
    if [ "${lane}" = release ]; then
        if [ -n "${CD_DATA}" ]; then
            echo "gate_local: release again, on the CD's copy"
            step env LAETOLI_GAME_DATA="${CD_DATA}" sh scripts/ctest_audit.sh release -j "${JOBS}"
        else
            echo "gate_local: no CD's copy at game_data_cd, so nothing played from it"
        fi
    fi
done
[ -z "${LANES}" ] || step sh scripts/fuzz_smoke.sh
echo "gate_local: OK"
