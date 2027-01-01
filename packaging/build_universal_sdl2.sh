#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
# A static SDL2 for both Mac architectures, into a prefix, for the release's app: Homebrew's is one architecture and a dylib. Linked in,
# the app carries no library and nothing rewrites install names (Olduvai's dylibbundler builds were killed or hung on macOS 26).
# SDL2 is zlib-licensed, so linking it in asks nothing more. Pinned and checksummed; does nothing when the prefix holds this version.
#
#   packaging/build_universal_sdl2.sh <prefix> [<lowest macOS>]
set -eu
prefix="${1:?usage: build_universal_sdl2.sh <prefix> [<lowest macOS>]}"
min="${2:-11.0}"
SDL_VER="2.32.10"
SDL_SHA256="5f5993c530f084535c65a6879e9b26ad441169b3e25d789d83287040a9ca5165"
lib="${prefix}/lib/libSDL2.a"
stamp="${prefix}/.sdl2-${SDL_VER}-macos-${min}"
if [ -f "${lib}" ] && [ -f "${stamp}" ] && lipo -archs "${lib}" | grep -q "x86_64 arm64"; then
    echo "build_universal_sdl2: SDL2 ${SDL_VER} for macOS ${min} already in ${prefix}"
    exit 0
fi
work=$(mktemp -d)
trap 'rm -rf "${work}"' EXIT
curl -fsSL "https://github.com/libsdl-org/SDL/releases/download/release-${SDL_VER}/SDL2-${SDL_VER}.tar.gz" -o "${work}/sdl2.tar.gz"
echo "${SDL_SHA256}  ${work}/sdl2.tar.gz" | shasum -a 256 -c - > /dev/null
tar xzf "${work}/sdl2.tar.gz" -C "${work}"
# -w: SDL's warnings are upstream's, and they'd drown ours. By the environment, as -DCMAKE_C_FLAGS would replace the platform's.
export CFLAGS="${CFLAGS:-} -w" OBJCFLAGS="${OBJCFLAGS:-} -w"
cmake -S "${work}/SDL2-${SDL_VER}" -B "${work}/build" -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64" \
    -DCMAKE_OSX_DEPLOYMENT_TARGET="${min}" -DCMAKE_INSTALL_PREFIX="${prefix}" -DSDL_TEST=OFF -DSDL_SHARED=OFF -DSDL_STATIC=ON > /dev/null
cmake --build "${work}/build" -j > /dev/null
cmake --install "${work}/build" > /dev/null
rm -f "${prefix}"/.sdl2-*
touch "${stamp}"
echo "build_universal_sdl2: SDL2 ${SDL_VER}, $(lipo -archs "${lib}"), macOS ${min} and later, in ${prefix}"
