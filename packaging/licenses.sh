# shellcheck shell=sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
# The third-party licence texts every desktop package carries, as one list, sourced by each packager (POSIX sh). A part compiled
# into the binary gets a line here and a row in THIRD-PARTY-NOTICES.md.
#
# Not listed: Laetoli's own LICENSE, which each package places itself; the Goldman fonts' OFL text, which travels with the fonts;
# stb_truetype, under the public-domain choice its header offers; doctest, which is only in the tests; and SDL2, zlib-licensed,
# which asks for its notice in source distributions only.

# <source, from the repo root> <name in the package>
license_texts() {
    cat <<'LIST'
src/presentation/enhance/LICENSE.MMPX.txt MMPX-LICENSE.txt
src/presentation/enhance/LICENSE.OmniScale.txt OmniScale-LICENSE.txt
LIST
}

# Copies them, with THIRD-PARTY-NOTICES.md, into <dir>. Non-zero when one is missing.
copy_license_texts() {   # <repo root> <dir>
    lt_root=$1 lt_dir=$2 lt_rc=0
    mkdir -p "${lt_dir}" || return 1
    cp "${lt_root}/THIRD-PARTY-NOTICES.md" "${lt_dir}/" || lt_rc=1
    while read -r lt_src lt_name; do
        cp -L "${lt_root}/${lt_src}" "${lt_dir}/${lt_name}" || lt_rc=1
    done <<LIST
$(license_texts)
LIST
    return "${lt_rc}"
}
