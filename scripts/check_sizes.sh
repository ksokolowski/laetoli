#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
# Files that keep growing are how a driver starts. No file under src/ goes over the limit, and main.cpp only decides what runs. Move a seam
# out rather than raising these: that's a decision for a commit of its own.
set -u
LIMIT=600
MAIN_LIMIT=100
fail=0
for f in $(git ls-files 'src/*.cpp' 'src/*.hpp'); do
    [ -f "${f}" ] || continue
    lines=$(wc -l < "${f}")
    limit="${LIMIT}"
    [ "${f}" = src/app/main.cpp ] && limit="${MAIN_LIMIT}"
    if [ "${lines}" -gt "${limit}" ]; then
        echo "check_sizes: ${f} has ${lines} lines, over ${limit}"
        fail=1
    fi
done
[ "${fail}" = 0 ] && echo "check_sizes: OK"
exit "${fail}"
