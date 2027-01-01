#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
# A handheld binary takes memset, memcpy, memmove, memcmp and bcmp from glibc (src/app/glibc_mem.c), not the compiler runtime's
# copies, which a toolchain change could quietly bring back; and exports none of them, or the loader binds glibc's call back to
# ours and it jumps to itself. After Olduvai's packaging/build_knulli_release.sh.
#   check_glibc_mem.sh BINARY      READELF names the reader, llvm-readelf by default
set -u
BIN=${1:?usage: check_glibc_mem.sh BINARY}
READELF=${READELF:-}
if [ -z "$READELF" ]; then
    for r in llvm-readelf /opt/homebrew/opt/llvm/bin/llvm-readelf /usr/local/opt/llvm/bin/llvm-readelf; do
        command -v "$r" > /dev/null 2>&1 && { READELF=$r; break; }
    done
fi
[ -n "$READELF" ] || { echo "check_glibc_mem: no llvm-readelf; set READELF" >&2; exit 2; }
syms=$("$READELF" --dyn-syms -W "$BIN") || { echo "check_glibc_mem: can't read $BIN" >&2; exit 2; }
fail=0
for f in memset memcpy memmove memcmp bcmp; do
    printf '%s\n' "$syms" | grep -E " UND ${f}@GLIBC" > /dev/null || { echo "check_glibc_mem: $BIN doesn't take $f from glibc" >&2; fail=1; }
    if printf '%s\n' "$syms" | grep -E " [0-9]+ ${f}(@|$)" > /dev/null; then
        echo "check_glibc_mem: $BIN exports its own $f" >&2
        fail=1
    fi
done
[ "$fail" = 0 ] && echo "check_glibc_mem: OK, the five from glibc, none exported"
exit "$fail"
