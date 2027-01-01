#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
# Runs a command and says what the machine had and how loaded it was meanwhile: CPUs, memory, and from vmstat's samples every
# five seconds the longest run queue, the most swap used, the pages swapped in and out, and the CPU split. For CI, where the
# runner's limits aren't otherwise seen. The command's status is the script's.
#
#   ci_load.sh COMMAND [ARGS...]
set -u
# In a container the machine's figures can be its host's: nproc counts the CPUs this job may run on, /proc and vmstat the host.
echo "ci_load: $(nproc 2>/dev/null || getconf _NPROCESSORS_ONLN) CPUs to run on, of $(getconf _NPROCESSORS_ONLN) online; $(awk '/^MemTotal:/ { printf "%d", $2 / 1024 }' /proc/meminfo 2>/dev/null) MB memory and $(awk '/^SwapTotal:/ { printf "%d", $2 / 1024 }' /proc/meminfo 2>/dev/null) MB swap as /proc sees it"
# The job's own cgroup, where there's one: its limit and the most it used, of memory and of swap.
cgroup() {
    for f in memory.max memory.peak memory.swap.max memory.swap.peak; do
        [ -r "/sys/fs/cgroup/${f}" ] || continue
        v="$(cat "/sys/fs/cgroup/${f}")"
        case "${v}" in max) printf ' %s none' "${f}" ;; *) printf ' %s %d MB' "${f}" "$((v / 1048576))" ;; esac
    done
}
if ! command -v vmstat > /dev/null; then
    echo "ci_load: no vmstat, the load not sampled"
    "$@"
    RC=$?
    echo "ci_load: cgroup:$(cgroup)"
    exit "${RC}"
fi
LOG="$(mktemp)"
trap 'rm -f "${LOG}"' EXIT
vmstat -n 5 > "${LOG}" &
V=$!
"$@"
RC=$?
kill "${V}" 2> /dev/null
wait "${V}" 2> /dev/null
# Columns: r b swpd free buff cache si so bi bo in cs us sy id wa st. The first sample is since boot, so it's skipped.
awk '$1 ~ /^[0-9]+$/ && ++n > 1 {
        if ($1 > r) r = $1; if ($3 > swap) swap = $3; if (free == "" || $4 < free) free = $4
        si += $7; so += $8; us += $13; sy += $14; id += $15; wa += $16; k++
    }
    END {
        if (k == 0) { print "ci_load: no samples"; exit }
        printf "ci_load: %d samples; run queue up to %d; swap used up to %d MB, %d MB in, %d MB out; free memory down to %d MB\n", \
            k, r, swap / 1024, si * 5 / 1024, so * 5 / 1024, free / 1024
        printf "ci_load: CPU %d%% user, %d%% system, %d%% idle, %d%% waiting on I/O\n", us / k, sy / k, id / k, wa / k
    }' "${LOG}"
echo "ci_load: cgroup:$(cgroup)"
exit "${RC}"
