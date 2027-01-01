#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
# Laetoli.app, for both Mac architectures with SDL2 linked in, in a compressed dmg: laetoli-<version>-macos-universal.dmg.
# The app is assembled here rather than by CMake, from the one laetoli binary every platform builds. Fonts go to
# Contents/Resources/fonts, as SDL_GetBasePath names Resources in a bundle. Ad-hoc signed only: it isn't notarised (SIGNING.md).
#
#   packaging/make_dmg_macos.sh       the build in build/universal, the dmg in the repo's root
set -eu
cd "$(dirname "$0")/.."
ver=$(sed -n 's/^project(laetoli VERSION \([0-9][0-9.]*\).*/\1/p' CMakeLists.txt)
[ -n "${ver}" ] || { echo "make_dmg: no version in CMakeLists.txt" >&2; exit 1; }
MIN=11.0   # the first macOS on Apple silicon
bdir=build/universal
prefix="$(pwd)/build/universal-sdl2"
sh packaging/build_universal_sdl2.sh "${prefix}" "${MIN}"
# SDL2_DIR named outright: a cached one from an earlier configure would win over the prefix and link Homebrew's dylib.
cmake -S . -B "${bdir}" -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" -DCMAKE_OSX_DEPLOYMENT_TARGET="${MIN}" \
    -DLAETOLI_STATIC_SDL=ON -DSDL2_DIR="${prefix}/lib/cmake/SDL2" -DCMAKE_PREFIX_PATH="${prefix}" > /dev/null
cmake --build "${bdir}" --target laetoli --parallel

out="laetoli-${ver}-macos-universal.dmg"
stage="${bdir}/dmg"
APP="${stage}/Laetoli.app"
bin="${APP}/Contents/MacOS/laetoli"
rm -rf "${stage}"
mkdir -p "${APP}/Contents/MacOS" "${APP}/Contents/Resources/fonts"
cp "${bdir}/laetoli" "${bin}"
sed -e "s/@VERSION@/${ver}/" -e "s/@MIN_MACOS@/${MIN}/" packaging/macos/Info.plist.in > "${APP}/Contents/Info.plist"
plutil -lint "${APP}/Contents/Info.plist" > /dev/null
cp assets/icon/laetoli.icns "${APP}/Contents/Resources/laetoli.icns"
cp "${bdir}"/fonts/* "${APP}/Contents/Resources/fonts/"
codesign --force --deep --sign - "${APP}"

# What the app needs: nothing outside the system, both architectures, and no macOS later than MIN. otool's lines for a fat binary
# include a header per architecture, unindented: only the indented ones are libraries.
if otool -L "${bin}" | grep -E '^[[:space:]]' | grep -vE '/usr/lib/|/System/Library/' | grep -q .; then
    echo "make_dmg: the binary needs a library outside the system:" >&2
    otool -L "${bin}" | grep -E '^[[:space:]]' | grep -vE '/usr/lib/|/System/Library/' >&2; exit 1
fi
lipo -archs "${bin}" | grep -q 'x86_64 arm64' || { echo "make_dmg: ${bin} isn't both architectures: $(lipo -archs "${bin}")" >&2; exit 1; }
for arch in arm64 x86_64; do
    minos=$(otool -arch "${arch}" -l "${bin}" | awk '/LC_BUILD_VERSION/ { f = 1 } f && $1 == "minos" { print $2; exit }')
    [ "${minos}" = "${MIN}" ] || { echo "make_dmg: the ${arch} slice wants macOS ${minos}, not ${MIN}" >&2; exit 1; }
done
"${bin}" --version || { echo "make_dmg: the app's binary doesn't run" >&2; exit 1; }

ln -s /Applications "${stage}/Applications"
cp LICENSE "${stage}/LICENSE.txt"
. packaging/licenses.sh
copy_license_texts . "${stage}/licenses"
rm -f "${out}"
hdiutil create -volname Laetoli -srcfolder "${stage}" -ov -format UDZO "${out}" > /dev/null
echo "make_dmg: ${out}"
