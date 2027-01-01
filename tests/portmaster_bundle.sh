#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
# The PortMaster package (packaging/build_port_portmaster.sh): the layout and metadata PortMaster-New's build_release.py --do-check
# wants, a launcher that takes its device facts from PortMaster, and nothing of the game's. Skips (77) without bash and python3, or
# where files have no executable bit.
#
#   portmaster_bundle.sh SCRIPT
set -eu
SCRIPT="$1"
command -v bash >/dev/null 2>&1 && command -v python3 >/dev/null 2>&1 || { echo "portmaster_bundle: SKIP, needs bash and python3"; exit 77; }
T=$(mktemp -d "${TMPDIR:-/tmp}/portmaster_bundle.XXXXXX"); trap 'rm -rf "$T"' EXIT
# Skips (77) where chmod can't set the executable bit the package is held to: on Windows, NTFS has none.
: > "$T/probe"; chmod 755 "$T/probe"; [ -x "$T/probe" ] || { echo "portmaster_bundle: SKIP, no executable bit here"; exit 77; }
chmod 644 "$T/probe"; [ ! -x "$T/probe" ] || { echo "portmaster_bundle: SKIP, no executable bit here"; exit 77; }
printf 'bin64' > "$T/bin64"
printf 'bin32' > "$T/bin32"
P="$T/out"
bash "$SCRIPT" --binary-aarch64 "$T/bin64" --binary-armhf "$T/bin32" --out "$P" --release-zip "$T/laetoli.zip" >/dev/null
fail=0
bad() { echo "portmaster_bundle: FAIL, $*"; fail=1; }

# The listing at the root, the port in laetoli/.
for f in port.json README.md screenshot.png cover.png gameinfo.xml Laetoli.sh laetoli/laetoli.aarch64 laetoli/laetoli.armhf laetoli/laetoli.gptk \
         laetoli/README.txt laetoli/game/PUT-FILES-HERE.txt laetoli/fonts/Goldman-Regular.ttf laetoli/fonts/Goldman-Bold.ttf \
         laetoli/licenses/LICENSE.laetoli.txt laetoli/licenses/LICENSE.Goldman.txt laetoli/licenses/LICENSE.MMPX.txt \
         laetoli/licenses/LICENSE.OmniScale.txt laetoli/licenses/LICENSE.stb_truetype.txt laetoli/licenses/THIRD-PARTY-NOTICES.md; do
    [ -s "$P/$f" ] || bad "missing $f"
done
for f in laetoli/laetoli.aarch64 laetoli/laetoli.armhf; do [ -x "$P/$f" ] || bad "$f isn't executable"; done
[ ! -x "$P/Laetoli.sh" ] || bad "Laetoli.sh is executable; PortMaster keeps launchers 644"
# Nothing of the game's: game/ holds its note and no more.
[ "$(ls "$P/laetoli/game" | wc -l | tr -d ' ')" = 1 ] || bad "game/ holds more than its note"
[ -z "$(find "$P" -iname '*.SQZ' -o -iname '*.TRK')" ] || bad "game files in the package"
# The launcher takes the device from PortMaster and sets none of its own.
grep -q 'source \$controlfolder/control.txt' "$P/Laetoli.sh" || bad "the launcher doesn't read control.txt"
grep -q 'laetoli.\${DEVICE_ARCH}' "$P/Laetoli.sh" || bad "the launcher doesn't pick the binary by DEVICE_ARCH"
grep -q -- '--handheld' "$P/Laetoli.sh" || bad "the launcher doesn't ask for the handheld's pad layout"
grep -q 'pm_finish' "$P/Laetoli.sh" || bad "the launcher doesn't end with pm_finish"
! grep -q 'SDL_VIDEODRIVER' "$P/Laetoli.sh" || bad "the launcher sets a video driver of its own"
# The words a player reads: never the ones the project doesn't use.
! grep -rqiwE 'extract[a-z]*|rip|ripped|dump[a-z]*|decompil[a-z]*' "$P/README.md" "$P/laetoli/README.txt" "$P/port.json" "$P/gameinfo.xml" || bad "a word the project doesn't use"

python3 - "$P" "$T/laetoli.zip" <<'PY' || fail=1
import json, struct, sys, zipfile, xml.etree.ElementTree as ET
p, z = sys.argv[1], sys.argv[2]
bad = []
j = json.load(open(f"{p}/port.json", encoding="utf-8"))
a = j["attr"]
if j["version"] != 4: bad.append("port.json isn't version 4")
if j["name"] != "laetoli.zip" or j["items"] != ["Laetoli.sh", "laetoli"]: bad.append("port.json's name or items")
if a["title"] != "Laetoli": bad.append("the title is the engine's name")
if a["rtr"] is not False: bad.append("ready to run: the player brings the game")
if a["arch"] != ["aarch64", "armhf"]: bad.append("both architectures")
if a["genres"] != ["platformer"] or a["availability"] != "paid" or a["runtime"] != []: bad.append("genres, availability or runtime")
for key in ("desc", "inst", "porter", "min_glibc", "store"):
    if not a.get(key): bad.append(f"port.json has no {key}")
g = ET.parse(f"{p}/gameinfo.xml").getroot().find("game")
if g.findtext("path") != "./Laetoli.sh" or g.findtext("name") != "Laetoli" or g.findtext("image") != "./laetoli/screenshot.png": bad.append("gameinfo.xml's path, name or image")
for shot in ("screenshot.png", "cover.png"):
    with open(f"{p}/{shot}", "rb") as f:
        head = f.read(24)
    if head[:8] != b"\x89PNG\r\n\x1a\n" or struct.unpack(">II", head[16:24]) != (640, 480): bad.append(f"{shot} isn't a 640 by 480 PNG")
names = set(zipfile.ZipFile(z).namelist())
if any(not (n == "Laetoli.sh" or n.startswith("laetoli/")) for n in names): bad.append("the zip holds more than Laetoli.sh and laetoli/")
for inside in ("laetoli/port.json", "laetoli/gameinfo.xml", "laetoli/screenshot.png", "laetoli/cover.png", "laetoli/laetoli.aarch64"):
    if inside not in names: bad.append(f"the zip has no {inside}")
for b in bad: print("portmaster_bundle: FAIL,", b)
sys.exit(1 if bad else 0)
PY
[ "$fail" = 0 ] || exit 1
echo "portmaster_bundle: OK"
