#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
# laetoli-<version>-x86_64.AppImage, on Olduvai's model: SDL2 and what it needs bundled by linuxdeploy, the fonts beside the binary,
# the licences, and an AppStream file. No game content.
#
#   packaging/build_appimage_linux.sh             a local build
#   packaging/build_appimage_linux.sh --release   with update information and its .zsync, as the GitHub release ships
#
# The name is set here, not by a later rename, as a .zsync names the file it was made for.
#
# An AppImage runs only where glibc and libstdc++ are as new as the build's, and neither is bundled: the release builds in a
# digest-pinned ubuntu:22.04 container, and the floors below are asserted from the result, not trusted from the image.
set -euo pipefail

release=""
case "${1:-}" in
    "") ;;
    --release) release=1 ;;
    *) echo "usage: $0 [--release]" >&2; exit 2 ;;
esac

here="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
version="$(sed -n 's/^project(laetoli VERSION \([0-9][0-9.]*\).*/\1/p' "${here}/CMakeLists.txt")"
[[ -n "${version}" ]] || { echo "build_appimage: no version in CMakeLists.txt" >&2; exit 1; }
app_id="io.github.ksokolowski.laetoli"   # the AppStream id, which the desktop file is named for
update_info="gh-releases-zsync|ksokolowski|laetoli|latest|laetoli-*x86_64.AppImage.zsync"
build_dir="${here}/build/appimage"
appdir="${build_dir}/AppDir"
tools_dir="${build_dir}/tools"
export APPIMAGE_EXTRACT_AND_RUN=1   # the tools run without FUSE, as in a container

# Tagged releases, checked before they run. Bump the URL and the sum together.
LINUXDEPLOY_URL="https://github.com/linuxdeploy/linuxdeploy/releases/download/1-alpha-20251107-1/linuxdeploy-x86_64.AppImage"
LINUXDEPLOY_SHA256="c20cd71e3a4e3b80c3483cef793cda3f4e990aca14014d23c544ca3ce1270b4d"
APPIMAGETOOL_URL="https://github.com/AppImage/appimagetool/releases/download/1.9.1/appimagetool-x86_64.AppImage"
APPIMAGETOOL_SHA256="ed4ce84f0d9caff66f50bcca6ff6f35aae54ce8135408b3fa33abfc3cb384eb0"

fetch_tool() {   # <url> <dest> <sha256>
    if [[ ! -x "$2" ]]; then
        mkdir -p "$(dirname "$2")"
        curl -fsSL "$1" -o "$2"
        if ! echo "$3  $2" | sha256sum -c - > /dev/null; then
            echo "build_appimage: $(basename "$2") doesn't match its sum, and isn't run" >&2; rm -f "$2"; exit 1
        fi
        chmod +x "$2"
    fi
}

cmake -S "${here}" -B "${build_dir}" -DCMAKE_BUILD_TYPE=Release > /dev/null
cmake --build "${build_dir}" --parallel "$(nproc)" --target laetoli

rm -rf "${appdir}"
install -Dm755 "${build_dir}/laetoli" "${appdir}/usr/bin/laetoli"
install -d "${appdir}/usr/bin/fonts"
cp "${build_dir}"/fonts/* "${appdir}/usr/bin/fonts/"
install -d "${appdir}/usr/bin/licenses"
cp "${here}/LICENSE" "${appdir}/usr/bin/licenses/LICENSE.txt"
# shellcheck source=packaging/licenses.sh
. "${here}/packaging/licenses.sh"
copy_license_texts "${here}" "${appdir}/usr/bin/licenses"
cp "${here}/packaging/linux/laetoli.desktop" "${build_dir}/${app_id}.desktop"
cp "${here}/assets/icon/laetoli-256.png" "${build_dir}/laetoli.png"

# The release date is the commit's. Named .appdata.xml, the older name the spec allows, which appimagetool looks for.
release_date="$(git -C "${here}" log -1 --format=%cs 2>/dev/null || date -u +%F)"
metainfo="${appdir}/usr/share/metainfo/${app_id}.appdata.xml"
install -d "$(dirname "${metainfo}")"
sed -e "s/@VERSION@/${version}/" -e "s/@DATE@/${release_date}/" "${here}/packaging/linux/${app_id}.appdata.xml.in" > "${metainfo}"
if command -v appstreamcli > /dev/null 2>&1; then
    appstreamcli validate --no-net "${metainfo}"
elif [[ -n "${release}" ]]; then
    echo "build_appimage: a release validates its AppStream file: install appstream" >&2; exit 1
else
    echo "build_appimage: no appstreamcli, so the AppStream file isn't validated"
fi

# libasound stays the host's: it loads the host's plugins (PipeWire's, PulseAudio's), and a bundled one finds none.
fetch_tool "${LINUXDEPLOY_URL}" "${tools_dir}/linuxdeploy" "${LINUXDEPLOY_SHA256}"
"${tools_dir}/linuxdeploy" --appdir "${appdir}" --executable "${appdir}/usr/bin/laetoli" \
    --desktop-file "${build_dir}/${app_id}.desktop" --icon-file "${build_dir}/laetoli.png" --exclude-library 'libasound.so*'

# The floors. The highest version each ELF asks of glibc, libstdc++ and its ABI is the oldest system it starts on. Raising one
# drops distributions, so it's an edit with its reason, not a measurement taken as it comes. 2.35 and GCC 12's libstdc++ are
# Ubuntu 22.04's and Mint 21's.
GLIBC_MAX="${LAETOLI_GLIBC_MAX:-2.35}"
GLIBCXX_MAX="${LAETOLI_GLIBCXX_MAX:-3.4.30}"
CXXABI_MAX="${LAETOLI_CXXABI_MAX:-1.3.13}"

highest_ver() {   # <file> <prefix: GLIBC_, GLIBCXX_ or CXXABI_>; .gnu.version_r is what ld.so asks for at start
    readelf --wide -V "$1" 2>/dev/null | sed -n "s/.*Name: $2\([0-9][0-9.]*\).*/\1/p" | sort -V | tail -1
}
above() { [[ "$(printf '%s\n%s\n' "$1" "$2" | sort -V | tail -1)" != "$2" ]]; }   # <got> <max>

seen=""
bad=""
for f in "${appdir}/usr/bin/laetoli" "${appdir}"/usr/lib/*.so*; do
    [[ -f "${f}" ]] || continue
    for pair in "GLIBC_ ${GLIBC_MAX}" "GLIBCXX_ ${GLIBCXX_MAX}" "CXXABI_ ${CXXABI_MAX}"; do
        read -r prefix max <<< "${pair}"
        got="$(highest_ver "${f}" "${prefix}")"
        [[ -n "${got}" ]] || continue
        [[ "${prefix}" == GLIBC_ ]] && seen=1
        if above "${got}" "${max}"; then
            echo "build_appimage: $(basename "${f}") needs ${prefix}${got}, above the floor ${prefix}${max}:" >&2
            readelf --wide --dyn-syms "${f}" 2>/dev/null | grep -F "${prefix}${got}" | head -5 >&2
            bad=1
        fi
    done
done
# A scan that found nothing is broken, not passing.
[[ -n "${seen}" ]] || { echo "build_appimage: the floor scan read no ELF" >&2; exit 1; }
[[ -z "${bad}" ]] || { echo "build_appimage: this AppImage wouldn't start on the oldest system it's for" >&2; exit 1; }
for prefix in GLIBC_ GLIBCXX_ CXXABI_; do
    echo "build_appimage: laetoli asks for ${prefix}$(highest_ver "${appdir}/usr/bin/laetoli" "${prefix}") at most"
done

# The libraries bundled, with their packages and versions, for anyone who wants their source.
{
    echo "Shared libraries bundled in this AppImage, from $(. /etc/os-release && echo "${PRETTY_NAME:-an unknown system}")."
    echo "The source of each is its distribution's source package of the version below, or the upstream project."
    echo
    for so in "${appdir}"/usr/lib/*.so*; do
        [[ -e "${so}" ]] || continue
        base="$(basename "${so}")"
        pkg="$(dpkg -S "${base}" 2>/dev/null | head -1 | cut -d: -f1 || true)"
        ver=""
        [[ -n "${pkg}" ]] && ver="$(dpkg-query -W -f '${Version}' "${pkg}" 2>/dev/null || true)"
        echo "${base}${pkg:+  (${pkg} ${ver})}"
    done
} > "${appdir}/usr/bin/licenses/BUNDLED-LIBRARIES.txt"

fetch_tool "${APPIMAGETOOL_URL}" "${tools_dir}/appimagetool" "${APPIMAGETOOL_SHA256}"
out="${here}/laetoli-${version}-x86_64.AppImage"
# -n: appimagetool's own AppStream check fetches the homepage and screenshots, which fail while the repo is private, as at the
# dry run. The file was validated above, offline.
rm -f "${out}" "${out}.zsync"
if [[ -n "${release}" ]]; then
    "${tools_dir}/appimagetool" -n -u "${update_info}" "${appdir}" "${out}"
    [[ -s "${out}.zsync" ]] || { echo "build_appimage: no .zsync beside the AppImage, so updates wouldn't work" >&2; exit 1; }
else
    "${tools_dir}/appimagetool" -n "${appdir}" "${out}"
fi
"${out}" --version || { echo "build_appimage: the AppImage doesn't run" >&2; exit 1; }
echo "build_appimage: ${out##*/}${release:+ and its .zsync}"
