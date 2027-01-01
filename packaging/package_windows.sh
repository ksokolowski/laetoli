#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
# laetoli-<version>-windows-x86_64.zip from an MSVC build: a laetoli/ folder with the exe (static runtime, so no VC++
# redistributable), SDL2.dll beside it, the fonts, the licences and a short readme. No game content. Runs in Git's sh.
#
#   [BUILD_DIR=build/release] packaging/package_windows.sh
set -eu
cd "$(dirname "$0")/.."
BUILD_DIR="${BUILD_DIR:-build/release}"
ver=$(sed -n 's/^project(laetoli VERSION \([0-9][0-9.]*\).*/\1/p' CMakeLists.txt)
[ -n "${ver}" ] || { echo "package_windows: no version in CMakeLists.txt" >&2; exit 1; }
out="laetoli-${ver}-windows-x86_64.zip"
stage="${BUILD_DIR}/zip"
dir="${stage}/laetoli"
rm -rf "${stage}"
mkdir -p "${dir}/fonts"
cp "${BUILD_DIR}/laetoli.exe" "${BUILD_DIR}/SDL2.dll" "${dir}/"
cp "${BUILD_DIR}"/fonts/* "${dir}/fonts/"
cp LICENSE "${dir}/LICENSE.txt"
. packaging/licenses.sh
copy_license_texts . "${dir}/licenses"
# CRLF, for Notepad before Windows 10's.
sed 's/$/\r/' > "${dir}/README.txt" <<EOF
Laetoli ${ver}
==============

A new engine for Prehistorik 2. It ships no game content: you need your own
copy of the game's files, for example "Prehistorik 1+2" from GOG.com.

Run laetoli.exe. A GOG install in C:\GOG Games is found by itself; otherwise
Laetoli asks once for the folder with PRE2.SQZ and remembers it. From a
terminal, laetoli.exe --game-dir "C:\path\to\the files" names it outright.

Settings and saves are in %APPDATA%\laetoli.

This build isn't signed, so the first start may show "Windows protected your
PC": choose "More info", then "Run anyway". SHA256SUMS.txt on the release page
lists each download's sum.

Laetoli is GPL-3.0-or-later (LICENSE.txt); the parts it includes and their
licences are in licenses\. Source and documentation:
https://github.com/ksokolowski/laetoli
EOF
rm -f "${out}"
if command -v zip > /dev/null 2>&1; then
    (cd "${stage}" && zip -qr - laetoli) > "${out}"
else
    # Git for Windows has no zip; PowerShell's makes the same layout.
    powershell.exe -NoProfile -Command "Compress-Archive -Path '$(cygpath -w "${dir}")' -DestinationPath '$(cygpath -w "$(pwd)/${out}")' -Force"
fi
echo "package_windows: ${out}"
