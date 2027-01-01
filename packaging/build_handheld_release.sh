#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
# laetoli-<version>-portmaster.zip, the handhelds' download, built on a Mac or Linux with zig, after Olduvai's
# build_knulli_release.sh. Both ARM binaries from one source tree, stripped and checked, then build_port_portmaster.sh packs them.
# Run it on the export the release publishes, so the build ID is that commit's; a -dirty one is warned of.
#
#   build_handheld_release.sh --src TREE --out DIR [--check PORTMASTER_NEW]
#
#   --check   a PortMaster-New checkout: its tools/build_release.py --do-check runs on the package, in a worktree made and removed
#             here, so the checkout isn't touched
#
# Needs zig, llvm-strip and llvm-objdump (Homebrew's llvm), python3, and SDL2 built for each target in a sysroot:
# $LAETOLI_CROSS/sysroot (aarch64) and $LAETOLI_CROSS/sysroot-armhf, ~/olduvai_cross by default. Headers and a libSDL2 to link
# against are all it needs: the device's own SDL2 is used when the game runs.
set -euo pipefail

SRC="" OUT="" CHECK=""
CROSS="${LAETOLI_CROSS:-$HOME/olduvai_cross}"
while [ $# -gt 0 ]; do
    case "$1" in
        --src) SRC="$2"; shift 2 ;;
        --out) OUT="$2"; shift 2 ;;
        --check) CHECK="$2"; shift 2 ;;
        -h|--help) sed -n '4,17p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        *) echo "build_handheld_release: unknown option '$1'" >&2; exit 2 ;;
    esac
done
[ -n "${SRC}" ] && [ -n "${OUT}" ] || { echo "build_handheld_release: --src and --out are required" >&2; exit 2; }
SRC=$(cd "${SRC}" && pwd -P)
mkdir -p "${OUT}"
OUT=$(cd "${OUT}" && pwd -P)
case "${OUT}/" in "${SRC}/"*) echo "build_handheld_release: --out must be outside the source tree" >&2; exit 1 ;; esac
tool() {   # <name>: on the PATH, or Homebrew's llvm
    command -v "$1" 2> /dev/null || { [ -x "/opt/homebrew/opt/llvm/bin/$1" ] && echo "/opt/homebrew/opt/llvm/bin/$1"; } ||
        { echo "build_handheld_release: needs $1 (brew install llvm)" >&2; exit 2; }
}
ZIG=$(command -v zig) || { echo "build_handheld_release: needs zig" >&2; exit 2; }
STRIP=$(tool llvm-strip)
OBJDUMP=$(tool llvm-objdump)
export OBJDUMP
VER=$(sed -n 's/^project(laetoli VERSION \([0-9][0-9.]*\).*/\1/p' "${SRC}/CMakeLists.txt")
[ -n "${VER}" ] || { echo "build_handheld_release: no version in ${SRC}/CMakeLists.txt" >&2; exit 1; }

# The compiler as CMake wants it, a program per tool: wrappers that call zig for the target, glibc 2.17.
wrappers() {   # <dir> <prefix> <zig target>
    mkdir -p "$1"
    printf '#!/bin/sh\nexec "%s" cc --target=%s -Wno-nullability-completeness "$@"\n' "${ZIG}" "$3" > "$1/$2-gcc"
    printf '#!/bin/sh\nexec "%s" c++ --target=%s -Wno-nullability-completeness "$@"\n' "${ZIG}" "$3" > "$1/$2-g++"
    printf '#!/bin/sh\nexec "%s" ar "$@"\n' "${ZIG}" > "$1/$2-ar"
    printf '#!/bin/sh\nexec "%s" ranlib "$@"\n' "${ZIG}" > "$1/$2-ranlib"
    chmod +x "$1/$2"-*
}

build() {   # <arch> <sysroot> <prefix> <zig target>
    local arch="$1" sysroot="${CROSS}/$2" b="${OUT}/build-$1"
    [ -d "${sysroot}/usr/lib/cmake/SDL2" ] || { echo "build_handheld_release: no SDL2 in ${sysroot}" >&2; exit 2; }
    wrappers "${OUT}/xtool-${arch}" "$3" "$4"
    cmake -S "${SRC}" -B "${b}" -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE="${SRC}/cmake/toolchains/${arch}-zig.cmake" \
        -DLAETOLI_ZIG_SYSROOT="${sysroot}" -DLAETOLI_ZIG_XTOOL="${OUT}/xtool-${arch}" -DSDL2_DIR="${sysroot}/usr/lib/cmake/SDL2" > /dev/null
    cmake --build "${b}" --target laetoli --parallel > /dev/null
    "${STRIP}" -o "${OUT}/laetoli.${arch}" "${b}/laetoli"
    # The hardware divide check reads the symbols, which the stripped copy hasn't.
    if [ "${arch}" = armhf ]; then sh "${SRC}/scripts/check_hwdiv.sh" "${b}/laetoli" > /dev/null; fi
    echo "  laetoli.${arch}  ($(wc -c < "${OUT}/laetoli.${arch}" | tr -d ' ') bytes)"
}
echo "Laetoli ${VER}, the handhelds' binaries from ${SRC}:"
build aarch64 sysroot aarch64-linux aarch64-linux-gnu.2.17
build armhf sysroot-armhf arm-linux-gnueabihf arm-linux-gnueabihf.2.17

ZIP="laetoli-${VER}-portmaster.zip"
rm -rf "${OUT:?}/portmaster" "${OUT:?}/${ZIP:?}"
bash "${SRC}/packaging/build_port_portmaster.sh" --binary-aarch64 "${OUT}/laetoli.aarch64" --binary-armhf "${OUT}/laetoli.armhf" \
    --out "${OUT}/portmaster" --release-zip "${OUT}/${ZIP}" > /dev/null
echo "  ${ZIP}  ($(wc -c < "${OUT}/${ZIP}" | tr -d ' ') bytes)"

# Nothing of the machine it was built on goes out: a home folder names its owner.
if grep -raqE "/Users/|/home/|${HOME}|${CROSS}" "${OUT}/portmaster"; then
    grep -raoE "(/Users/|/home/|${HOME}|${CROSS})[[:alnum:]_./-]*" "${OUT}/portmaster" | sort -u | head >&2
    echo "build_handheld_release: the package names a folder of the machine it was built on" >&2; exit 1
fi

if [ -n "${CHECK}" ]; then
    wt=$(mktemp -d)
    git -C "${CHECK}" worktree add -q --detach "${wt}/pmn" HEAD
    trap 'git -C "${CHECK}" worktree remove --force "${wt}/pmn"; rm -rf "${wt:?}"' EXIT
    rm -rf "${wt}/pmn/ports/laetoli"
    cp -R "${OUT}/portmaster" "${wt}/pmn/ports/laetoli"
    # Its exit status covers every port, and a sparse checkout has most of them missing: the verdict read is laetoli's own.
    log="${OUT}/portmaster-check.log"
    (cd "${wt}/pmn" && python3 tools/build_release.py --do-check) > "${log}" 2>&1 || true
    if grep -q '^- Creating laetoli.zip' "${log}" && ! grep -q '^Bad port laetoli$' "${log}"; then
        echo "  PortMaster's check: laetoli passes (portmaster-check.log)"
    else
        grep -A12 '^Bad port laetoli$' "${log}" >&2 || tail -20 "${log}" >&2
        echo "build_handheld_release: PortMaster's check failed on laetoli (${log})" >&2; exit 1
    fi
fi

# Not grep -m1 or head: under pipefail, a pipe closed early kills strings, and the script with it.
bid=$(strings "${OUT}/laetoli.aarch64" | grep -E '^[0-9a-f]{7}(-dirty)?, (built )?[0-9]{4}-' | sed -n 1p || true)
echo "  build ID: ${bid:-<not found>}"
case "${bid}" in *-dirty*|"") echo "  WARNING: not a clean commit's build, so not a release's" >&2 ;; esac
echo "SHA-256, for SHA256SUMS.txt:"
(cd "${OUT}" && shasum -a 256 "${ZIP}")
