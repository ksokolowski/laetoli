#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
# Pages a second through the attract demo, flat out: a report, for a before and after on the same machine. It leaves out level load, and
# everything a window adds unless MODE is window. Wall time wobbles on a busy machine, so compare medians.
#
#   timedemo_rate.sh [BINARY] [GAME_DIR] [RUNS] [demo|window]
set -u
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
BINARY="${1:-${ROOT}/build/release/laetoli}"
GAME="${2:-${LAETOLI_GAME_DATA:-${ROOT}/game_data}}"
RUNS="${3:-7}"
MODE="${4:-demo}"
i=0
while [ "${i}" -lt "${RUNS}" ]; do
    "${BINARY}" --game-dir "${GAME}" --timedemo "${MODE}" | sed -n 's/^timedemo: .*s, \([0-9]*\) pages a second.*/\1/p'
    i=$((i + 1))
done | sort -n | awk '{ v[NR] = $1 } END { printf "timedemo_rate: median %d pages a second (%d to %d), %d runs\n", v[int((NR + 1) / 2)], v[1], v[NR], NR }'
