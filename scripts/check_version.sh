#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
# The version CMake builds is the CHANGELOG's latest, so --version, About and a report name a version the CHANGELOG describes. Given a
# tag, as the release workflow gives it, the tag is v and that version, so a release never ships a binary that names another.
#
#   check_version.sh [<tag>]
set -u
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
built="$(sed -n 's/^project(laetoli VERSION \([0-9][0-9.]*\) .*/\1/p' "${ROOT}/CMakeLists.txt")"
latest="$(sed -n 's/^## \([0-9][0-9]*\.[0-9][0-9]*\.[0-9][0-9]*\).*/\1/p' "${ROOT}/CHANGELOG.md" | head -1)"
if [ -z "${built}" ] || [ "${built}" != "${latest}" ]; then
    echo "check_version: CMake builds '${built}', the CHANGELOG's latest is '${latest}'" >&2
    exit 1
fi
if [ $# -ge 1 ] && [ "$1" != "v${built}" ]; then
    echo "check_version: the tag is '$1', and CMake builds ${built}" >&2
    exit 1
fi
echo "check_version: OK, ${built}${1:+, tagged $1}"
