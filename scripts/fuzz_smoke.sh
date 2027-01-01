#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
# A short run of the decoders' fuzzer. The seeds are made fresh from the game files and kept out of the tree, as they hold their bytes.
#
#   fuzz_smoke.sh [SECONDS]
set -eu
SECONDS_TO_RUN="${1:-20}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "${ROOT}"
DATA="${LAETOLI_GAME_DATA:-${ROOT}/game_data}"
# Apple's clang has no libFuzzer, so LLVM's where brew has one.
CLANG=clang++
[ ! -x /opt/homebrew/opt/llvm/bin/clang++ ] || CLANG=/opt/homebrew/opt/llvm/bin/clang++
cmake --preset fuzz -DCMAKE_CXX_COMPILER="${CLANG}" > /dev/null
cmake --build --preset fuzz --target fuzz_formats > build/fuzz_build.log 2>&1 || { tail -5 build/fuzz_build.log; echo "fuzz_smoke: FAIL, it didn't build"; exit 1; }
T="$(mktemp -d "${TMPDIR:-/tmp}/fuzz.XXXXXX")"
trap 'rm -rf "${T}"' EXIT
mkdir "${T}/seeds"
# With no game files, as in CI, a fuzzer starts from nothing and still finds what's shallow.
for f in "${DATA}"/*.SQZ; do
    [ ! -f "${f}" ] || head -c 3000 "${f}" > "${T}/seeds/$(basename "${f}")"
done
if ! build/fuzz/fuzz_formats -max_total_time="${SECONDS_TO_RUN}" -rss_limit_mb=1024 -timeout=5 -max_len=16384 -artifact_prefix="${T}/" "${T}/seeds" > "${T}/log" 2>&1; then
    tail -20 "${T}/log"
    echo "fuzz_smoke: FAIL, its input's in ${T}, which goes when this ends: run longer by hand to keep it"
    exit 1
fi
echo "fuzz_smoke: OK, $(sed -n 's/^Done \([0-9]*\) runs.*/\1/p' "${T}/log") runs"
