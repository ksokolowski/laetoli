#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Copyright (C) 2026 Krzysztof Sokołowski
# Assemble the PortMaster package: the directory PortMaster-New's ports/laetoli/ would hold, and what its build_release.py zips.
# After Olduvai's packaging/build_port_portmaster.sh. Builds no binary, and ships no game content: game/ is empty, and the player
# copies their own files in. Refuses to write inside the repo.
#
#   --binary-aarch64 P   the aarch64 binary                      (required)
#   --binary-armhf P     the armhf binary                        (optional)
#   --porter NAME        port.json's porter            (default: the author)
#   --out O              the package directory
#   --release-zip F      also the zip PortMaster installs: Laetoli.sh and laetoli/ only, the store files inside laetoli/, where its
#                        installer reads them
#
# Every fact about a device comes from PortMaster when the launcher runs: control.txt and the firmware's module set the environment.
# The engine reads the pad itself, by the controller map PortMaster gives; gptokeyb runs for its Start+Select kill switch alone.
set -euo pipefail

BIN_AARCH64="" BIN_ARMHF="" OUT="" RELEASE_ZIP=""
PORTER="Krzysztof Sokołowski"
while [ $# -gt 0 ]; do
    case "$1" in
        --binary-aarch64) BIN_AARCH64="$2"; shift 2 ;;
        --binary-armhf)   BIN_ARMHF="$2"; shift 2 ;;
        --porter)         PORTER="$2"; shift 2 ;;
        --out)            OUT="$2"; shift 2 ;;
        --release-zip)    RELEASE_ZIP="$2"; shift 2 ;;
        -h|--help)        sed -n '4,16p' "$0" | sed 's/^# \{0,1\}//'; exit 0 ;;
        *) echo "build_port_portmaster: unknown option '$1'" >&2; exit 2 ;;
    esac
done
if [ -z "$BIN_AARCH64" ] || [ -z "$OUT" ]; then
    echo "build_port_portmaster: --binary-aarch64 and --out are required" >&2
    exit 2
fi

REPO_ROOT=$(cd "$(dirname "$0")/.." && pwd -P)
outside_repo() {   # <path>: its absolute form, or a refusal
    local abs
    abs="$(cd "$(dirname "$1")" && pwd -P)/$(basename "$1")"
    case "${abs}/" in
        "${REPO_ROOT}/"*) echo "build_port_portmaster: refusing to write inside the repo: ${abs}" >&2; return 1 ;;
    esac
    echo "$abs"
}
mkdir -p "$OUT"
OUT_ABS=$(outside_repo "$OUT") || exit 1
PORT="${OUT_ABS}/laetoli"
mkdir -p "$PORT"

# ── one binary per architecture ─────────────────────────────────────────────
ARCHES=()
add_arch() {   # <arch> <binary>
    [ -n "$2" ] || return 0
    cp -L "$2" "${PORT}/laetoli.$1"
    chmod +x "${PORT}/laetoli.$1"
    ARCHES+=("$1")
}
add_arch aarch64 "$BIN_AARCH64"
# A program's memory routines from glibc, and the armhf one's divides only in the copy picked at run time; the bundle's own test packs
# stand-in files, which aren't programs.
is_program() { [ -n "$1" ] && [ "$(head -c 4 "$1" | od -An -tx1 | tr -d ' \n')" = 7f454c46 ]; }
if is_program "$BIN_ARMHF"; then
    sh "${REPO_ROOT}/scripts/check_glibc_mem.sh" "$BIN_ARMHF" || exit 1
    sh "${REPO_ROOT}/scripts/check_hwdiv.sh" "$BIN_ARMHF" || exit 1
fi
if is_program "$BIN_AARCH64"; then
    sh "${REPO_ROOT}/scripts/check_glibc_mem.sh" "$BIN_AARCH64" || exit 1
fi
add_arch armhf "$BIN_ARMHF"

# ── fonts for the HD text, read from <the binary's folder>/fonts/ ───────────
mkdir -p "${PORT}/fonts"
cp -L "${REPO_ROOT}"/assets/fonts/*.ttf "${PORT}/fonts/"

# ── licenses/: one flat folder, LICENSE.<component>.txt, as PortMaster has them ─
L="${PORT}/licenses"
mkdir -p "$L"
cp "${REPO_ROOT}/LICENSE" "$L/LICENSE.laetoli.txt"
cp "${REPO_ROOT}/THIRD-PARTY-NOTICES.md" "$L/"
cp "${REPO_ROOT}/src/presentation/enhance/LICENSE.MMPX.txt" "${REPO_ROOT}/src/presentation/enhance/LICENSE.OmniScale.txt" "$L/"
cp "${REPO_ROOT}/assets/fonts/Goldman-OFL.txt" "$L/LICENSE.Goldman.txt"
# stb_truetype's licence is the end of its one file.
awk '/^ALTERNATIVE A - MIT License/ { on = 1 } on { print }' "${REPO_ROOT}/third_party/stb/stb_truetype.h" > "$L/LICENSE.stb_truetype.txt"
[ -s "$L/LICENSE.stb_truetype.txt" ] || { echo "build_port_portmaster: stb_truetype's licence text wasn't found in its header" >&2; exit 1; }

# ── game/: empty, with a note, as an empty folder doesn't survive every archiver ─
mkdir -p "${PORT}/game"
cat > "${PORT}/game/PUT-FILES-HERE.txt" <<'NOTE'
See ../README.txt, section "game".
NOTE

# ── gptokeyb: every button unassigned ───────────────────────────────────────
# The engine reads the pad through SDL itself; gptokeyb runs only for PortMaster's Start+Select kill switch.
{
    echo "# The pad is read by the engine itself (SDL game controller); gptokeyb runs for PortMaster's Start+Select kill switch only."
    for k in back start guide a b x y l1 l2 l3 r1 r2 r3 up down left right left_analog_up left_analog_down left_analog_left \
             left_analog_right right_analog_up right_analog_down right_analog_left right_analog_right a_hk b_hk x_hk y_hk l1_hk l2_hk \
             r1_hk r2_hk; do
        printf '%s = \\"\n' "$k"
    done
} > "${PORT}/laetoli.gptk"

# ── the launcher ────────────────────────────────────────────────────────────
cat > "${OUT_ABS}/Laetoli.sh" <<'LAUNCH'
#!/bin/bash

XDG_DATA_HOME=${XDG_DATA_HOME:-$HOME/.local/share}
if [ -d "/opt/system/Tools/PortMaster/" ]; then
  controlfolder="/opt/system/Tools/PortMaster"
elif [ -d "/opt/tools/PortMaster/" ]; then
  controlfolder="/opt/tools/PortMaster"
elif [ -d "$XDG_DATA_HOME/PortMaster/" ]; then
  controlfolder="$XDG_DATA_HOME/PortMaster"
else
  controlfolder="/roms/ports/PortMaster"
fi

source $controlfolder/control.txt
[ -f "${controlfolder}/mod_${CFW_NAME}.txt" ] && source "${controlfolder}/mod_${CFW_NAME}.txt"
get_controls

GAMEDIR=/$directory/ports/laetoli
BINARY=laetoli.${DEVICE_ARCH}

cd $GAMEDIR

> "$GAMEDIR/log.txt" && exec > >(tee "$GAMEDIR/log.txt") 2>&1

# Settings (conf/laetoli/play.json) and bug reports (data/laetoli/reports) stay in the port folder.
export XDG_CONFIG_HOME="$GAMEDIR/conf"
export XDG_DATA_HOME="$GAMEDIR/data"
export SDL_GAMECONTROLLERCONFIG="$sdl_controllerconfig"

chmod +x "$GAMEDIR/$BINARY"

# For PortMaster's Start+Select, which quits; the engine reads the pad itself.
$ESUDO chmod 666 /dev/uinput
$GPTOKEYB "$BINARY" -c "$GAMEDIR/laetoli.gptk" &

pm_platform_helper "$GAMEDIR/$BINARY"

# --handheld: the pad starts in Olduvai's Nintendo layout, as its port does; play.json's own mapping wins.
"$GAMEDIR/$BINARY" --game-dir ./game -f --handheld

pm_finish
LAUNCH

# ── the player's README, inside the port ────────────────────────────────────
cat > "${PORT}/README.txt" <<'README'
Laetoli (PortMaster)
====================

Laetoli is a native recreation of the ENGINE of Prehistorik 2 (1993).  It ships
no game content and reads your own game files.  Get the game from GOG.com
("Prehistorik 1+2").  GOG's release and Titus's 1995 CD, "10 Awesome Games",
are tested and work: both are the original DOS game.  Other DOS copies work if
they hold the same build, but none has been tested.


game  --  WHERE THE GAME FILES GO (the only step you must do)
-------------------------------------------------------------
Copy every .SQZ and .TRK file of your copy of the game into  ports/laetoli/game/ .
There are 52 of them: 40 ending in .SQZ (PRE2.SQZ, the levels, the pictures)
and 12 ending in .TRK (the music).  In GOG's install they are in the folder
data/PREH2/ , and on the 1995 CD in PREH2/ .  Nothing else is needed, and the
engine only reads them.


CONTROLS
--------
D-pad or left stick   move; up also jumps
A (right)             jump; picks in menus
B (bottom)            attack; back in menus
Start                 the menu: options, restart, cheats
Select + top button   cheats
Select + left button  a bug report
Select + R1 / L1      quicksave / quickload
Start + Select        quit (PortMaster)

This is Olduvai's handheld layout. The menu's Options - Controls - Gamepad
picks another, Xbox or Nintendo, or gives a button to jump, attack, the menu or
back by pressing it.


IF IT DOES NOT START
--------------------
Read  ports/laetoli/log.txt .  Its first line names the build; quote it in a
bug report.  If the game files are missing it says which folder it looked in.


LICENCE
-------
Laetoli is free software, GPL-3.0-or-later.  Every licence is in licenses/.
README

# ── the store listing: screenshot, metadata, README.md ──────────────────────
# Two curated stills, which assets/screenshots/README.md allows a port's listing: the frame at 2x with its bars, and Enhanced filling 4:3.
cp "${REPO_ROOT}/assets/screenshots/classic-l1-640x480.png" "${OUT_ABS}/screenshot.png"
cp "${REPO_ROOT}/assets/screenshots/enhanced-l1-640x480.png" "${OUT_ABS}/cover.png"

DESC="The 1993 caveman platformer on Laetoli, a native recreation of its engine. Classic plays it as it was; Enhanced adds sharp upscaled graphics, smooth motion and a wider picture. Switch any time under Options - Style."
INST="Needs your own copy of the game (GOG's Prehistorik 1+2 or Titus's 1995 CD, which are tested, or a DOS copy of the same build): copy all its .SQZ and .TRK files (52 files; GOG keeps them in data/PREH2/) into ports/laetoli/game/."
ARCH_JSON=$(printf '"%s", ' "${ARCHES[@]}"); ARCH_JSON="[${ARCH_JSON%, }]"
python3 - "$OUT_ABS/port.json" "$PORTER" "$DESC" "$INST" "$ARCH_JSON" <<'PY'
import json, sys
path, porter, desc, inst, arch = sys.argv[1:]
port = {
    "version": 4,
    "name": "laetoli.zip",
    "items": ["Laetoli.sh", "laetoli"],
    "items_opt": [],
    "attr": {
        "title": "Laetoli",
        "porter": [porter],
        "desc": desc,
        "desc_md": None,
        "inst": inst,
        "inst_md": None,
        "genres": ["platformer"],
        "image": None,
        "rtr": False,
        "exp": False,
        "runtime": [],
        "min_glibc": "2.17",
        "reqs": [],
        "store": [
            {
                "name": "GOG",
                "gameurl": "https://www.gog.com/en/game/prehistorik_12",
                "developerurl": "https://en.wikipedia.org/wiki/Titus_Interactive",
            }
        ],
        "availability": "paid",
        "arch": json.loads(arch),
    },
}
with open(path, "w", encoding="utf-8") as f:
    json.dump(port, f, indent=4, ensure_ascii=False)
    f.write("\n")
PY

# <name> is the engine's, never the game's; <developer> is the port's: naming the original's would say they made it.
cat > "${OUT_ABS}/gameinfo.xml" <<XML
<?xml version="1.0" encoding="utf-8"?>
<gameList>
  <game>
    <path>./Laetoli.sh</path>
    <name>Laetoli</name>
    <desc>${DESC}</desc>
    <releasedate>19930101T000000</releasedate>
    <developer>${PORTER}</developer>
    <genre>Platform</genre>
    <image>./laetoli/screenshot.png</image>
  </game>
</gameList>
XML

cat > "${OUT_ABS}/README.md" <<'MD'
## Notes

Laetoli is a native recreation of the engine of **Prehistorik 2** (1993). It
ships no game content: copy your own game files, every `.SQZ` and `.TRK` file
(52 files; GOG keeps them in `data/PREH2/`), into `ports/laetoli/game/`. The
game is sold by [GOG.com](https://www.gog.com/game/prehistorik_12).

Classic plays it as it was in 1993; Enhanced adds upscaled graphics, smooth
motion and a wider picture (the menu, Options - Style).

If Laetoli does not appear in Ports after installing, update the game list
(Start - Game Settings - Update Gamelists) or restart EmulationStation: on some
firmwares PortMaster's own refresh does not take effect.

Thanks to Titus Interactive, who created Prehistorik 2 in 1993. Laetoli is not
affiliated with or endorsed by them or by any rights holder.

## Controls

| Button | Action |
|--|--|
| D-pad / left stick | Move (up also jumps) |
| A (right) | Jump, pick in menus |
| B (bottom) | Attack, back in menus |
| Start | The menu: options, restart, cheats |
| Select + top / left face button | Cheats / a bug report |
| Select + R1 / L1 | Quicksave / quickload |
| Start + Select | Quit (PortMaster) |

This is Olduvai's handheld layout. The engine reads the pad itself; Options -
Controls - Gamepad picks another (Xbox, Nintendo) or gives a button to an action
by pressing it.

## Building

`packaging/build_port_portmaster.sh` in the engine's source assembles this
package from an aarch64 and an armhf binary.
MD

echo "PortMaster package ($(IFS=' '; echo "${ARCHES[*]}")) written to ${OUT_ABS}"
(cd "${OUT_ABS}" && find . -type f | sed 's|^\./||' | sort) |
    while IFS= read -r f; do
        printf '  %10s  %s\n' "$(wc -c < "${OUT_ABS}/${f}" | tr -d ' ')" "${f}"
    done

# ── the zip PortMaster installs ─────────────────────────────────────────────
# The directory above is PortMaster-New's layout, the store files beside the launcher. Its installer wants them inside the port
# folder, where it merges laetoli/gameinfo.xml into the game list. So the zip holds Laetoli.sh and laetoli/ only.
if [ -n "${RELEASE_ZIP}" ]; then
    mkdir -p "$(dirname "${RELEASE_ZIP}")"
    ZIP_ABS=$(outside_repo "${RELEASE_ZIP}") || exit 1
    python3 - "${OUT_ABS}" "${ZIP_ABS}" <<'PY'
import os, sys, zipfile
src, dst = sys.argv[1], sys.argv[2]
INSIDE = ("port.json", "gameinfo.xml", "README.md", "screenshot.png", "cover.png")   # root -> laetoli/
if os.path.exists(dst):
    os.remove(dst)
with zipfile.ZipFile(dst, "w", zipfile.ZIP_DEFLATED) as z:
    def put(path, arc):
        info = zipfile.ZipInfo(arc, date_time=(2026, 1, 1, 0, 0, 0))
        mode = 0o755 if os.access(path, os.X_OK) or arc.endswith(".sh") else 0o644
        info.external_attr = (0o100000 | mode) << 16
        info.compress_type = zipfile.ZIP_DEFLATED
        with open(path, "rb") as f:
            z.writestr(info, f.read())
    put(os.path.join(src, "Laetoli.sh"), "Laetoli.sh")
    for root, _dirs, files in sorted(os.walk(os.path.join(src, "laetoli"))):
        for name in sorted(files):
            path = os.path.join(root, name)
            put(path, os.path.relpath(path, src).replace(os.sep, "/"))
    for name in INSIDE:
        put(os.path.join(src, name), "laetoli/" + name)
PY
    echo "PortMaster release zip written to ${ZIP_ABS} ($(wc -c < "${ZIP_ABS}" | tr -d ' ') bytes)"
fi
