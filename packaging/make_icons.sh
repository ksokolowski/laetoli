#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
# Makes the icon's PNG sizes, the Windows .ico and the macOS .icns from assets/icon/laetoli.svg. Needs ImageMagick 7 and, for
# the .icns, macOS's iconutil. The results are committed, so a build needs neither.
#
#   make_icons.sh
set -eu
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
I="${ROOT}/assets/icon"
T="$(mktemp -d)"
trap 'rm -rf "${T}"' EXIT
png() { magick -background none -density 384 "${I}/laetoli.svg" -resize "$1x$1" -strip "PNG32:$2"; }
for n in 16 32 48 64 128 256 512 1024; do png "${n}" "${I}/laetoli-${n}.png"; done
magick "${I}/laetoli-16.png" "${I}/laetoli-32.png" "${I}/laetoli-48.png" "${I}/laetoli-256.png" "${I}/laetoli.ico"
S="${T}/laetoli.iconset"
mkdir -p "${S}"
for n in 16 32 128 256 512; do
    cp "${I}/laetoli-${n}.png" "${S}/icon_${n}x${n}.png"
    cp "${I}/laetoli-$((n * 2)).png" "${S}/icon_${n}x${n}@2x.png" 2> /dev/null || png $((n * 2)) "${S}/icon_${n}x${n}@2x.png"
done
iconutil -c icns -o "${I}/laetoli.icns" "${S}"
echo "make_icons: OK"
