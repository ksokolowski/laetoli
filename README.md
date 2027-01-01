# Laetoli

<p align="center"><img src="assets/icon/laetoli-256.png" alt="Laetoli's icon: two footprints walking" width="160"></p>

<p align="center"><a href="https://github.com/ksokolowski/laetoli/actions/workflows/ci.yml"><img src="https://github.com/ksokolowski/laetoli/actions/workflows/ci.yml/badge.svg?branch=main" alt="ci"></a> <a href="https://github.com/ksokolowski/laetoli/releases/latest"><img src="https://img.shields.io/github/v/release/ksokolowski/laetoli" alt="latest release"></a> <a href="https://github.com/ksokolowski/laetoli/releases"><img src="https://img.shields.io/github/downloads/ksokolowski/laetoli/total" alt="downloads"></a> <a href="https://github.com/sponsors/ksokolowski"><img src="https://img.shields.io/badge/Sponsor-%E2%99%A5-ea4aaa?logo=githubsponsors&logoColor=white" alt="sponsor"></a> <a href="https://ko-fi.com/styledconsole"><img src="https://img.shields.io/badge/Ko--fi-support-ff5e5b?logo=ko-fi&logoColor=white" alt="ko-fi"></a></p>

Remember **Prehistorik 2**? 1993: the caveman is back and hungry, with a club in
his fist and a world of bears, dinosaurs, snowy peaks and crystal caves
between him and dinner. If you played it on a 386
with a Sound Blaster, it is here again, and it plays the way you remember.
If you never met it, this is a proper 90s platformer: quick, funny, full of
hidden bonuses, and in no mood to explain itself.

**Laetoli** is a new engine for that game, in the spirit of
[Olduvai](https://github.com/ksokolowski/olduvai), its sibling for the first
Prehistorik. Play it as it was, pixel for pixel, or switch on Enhanced and
see the old levels drawn anew: smooth, wide, and at any resolution.

You bring the game files ([GOG sells them](#getting-the-game)); the engine
does the rest. No game data ships here, and a check on every change keeps it
that way.

## Status

**0.5.0, the first public beta.** The whole game is there, from its title to
its end: sixteen levels, their bosses, the world map, the warps and secret
routes, the passwords, the castle and the credits. It is held against the
original program, and a difference from 1993 is a bug. F5 in the game saves a
report, with a screenshot, the game's state and the keys pressed, which can be
played again exactly.

It runs on Windows, macOS and Linux, with gamepads and quicksave, and on Linux
handhelds through PortMaster. It's a **beta** because few people have played it
yet, on few machines; what's still rough is said in each release's notes.
[CHANGELOG.md](CHANGELOG.md) says what each version brings.

## Downloads

From the [latest release](https://github.com/ksokolowski/laetoli/releases/latest):

| System | File |
|---|---|
| Windows, 64-bit | `laetoli-<version>-windows-x86_64.zip`: unzip and run `laetoli.exe` |
| macOS, Apple silicon and Intel | `laetoli-<version>-macos-universal.dmg` |
| Linux, x86-64 | `laetoli-<version>-x86_64.AppImage` |
| Handhelds with PortMaster | `laetoli-<version>-portmaster.zip` |

The downloads aren't signed yet: [SIGNING.md](SIGNING.md) says how to open
them the first time, and how to check them against the release's sums.

## Screenshots

<table>
<tr>
<td align="center"><b>Classic</b>: as it was in 1993</td>
<td align="center"><b>Enhanced</b>: xBRF, widescreen, smooth motion, HD status bar</td>
</tr>
<tr>
<td><img src="assets/screenshots/classic-l1.png" alt="Classic mode, level 1" width="100%"></td>
<td><img src="assets/screenshots/enhanced-widescreen-l1.png" alt="Enhanced mode at 16:9, level 1" width="100%"></td>
</tr>
<tr>
<td colspan="2" align="center"><b>Enhanced at 32:9</b>: the same moment, with the level around it</td>
</tr>
<tr>
<td colspan="2"><img src="assets/screenshots/enhanced-ultrawide-l1.png" alt="Enhanced mode at 32:9, level 1" width="100%"></td>
</tr>
</table>

Frames of this engine running a legitimately owned copy of the game (see
[assets/screenshots](assets/screenshots/README.md)).

## Two ways to look at it

One switch apart, in *Options, Style*:

- **Classic** is the 1993 game: 320 by 200 in 16 colours, at the original's
  pace, scaled by whole pixels. Hard edges, the art's own dithering, and the
  quirks included.
- **Enhanced** doesn't add detail the artists never drew. It reads where the
  edges run and redraws them as clean curves, and smooth motion adds the
  steps between the game's own. The result is a soft, cartoon-like picture
  that keeps the original's shapes and colours: the retro feel, easy on the
  eyes, and friendly to younger players meeting it for the first time.

In between, *MMPX* keeps more of the pixel edges and the dithering, and
*Retro* is the original's pixels made larger.

## Features

**Enhanced:**

- Upscalers: xBRF (this engine's own, written from xBRZ's behaviour),
  OmniScale, MMPX, Eagle, Scale2x/3x and Retro, at 2× to 6×.
- Widescreen that shows more of the level, not black bars: 16:9, 21:9, up to
  32:9, and square screens too.
- Smooth motion at the display's rate, 60 Hz, 144 Hz or more.
- The status bar, menus and hints in an HD face.
- Full resolution on a Mac's Retina or 4K screen.
- *Enemies spawn: Wider*, an option that changes play: enemies come in as
  soon as the wider picture shows them, and everything the game has in the
  margin is drawn there.

**Sound:** the game's own music and effects, as the original sent them to
the card, or rendered in high quality, in stereo, with music and effects
volume.

**Also in the box:** Beginner and Expert, the game's passwords, a menu on
Esc to start at any level or restart one, key remapping, cheats for the hard
bits, F5 bug reports, and an install found by itself.

## Getting the game

The engine needs the original game files. GOG sells them, DRM-free, as
[Prehistorik 1+2](https://www.gog.com/game/prehistorik_12). On first run the
engine looks for a GOG install in its usual folder, and otherwise asks once
where the files are. It only reads them, and never changes or copies them.

The copy on Titus's 1995 CD, *10 Awesome Games*, works too: point the engine at
its `PREH2` folder, or at a copy of it.

## Playing

| Key | |
|---|---|
| Left, Right | Walk and run |
| Up | Jump |
| Down | Crouch, and go in or out of a cave or another door |
| Space or Enter | Attack |
| Esc | The menu: options, restart, quit |
| P | Pause, as the original |
| F5 | Save a bug report |
| Alt+Enter | Full screen |

*Options, Style* switches between Classic and Enhanced. For one run,
`--profile dos` starts in Classic and `--profile hd` in Enhanced.

Keys can be changed in *Options, Controls*. Every setting is in
[docs/SETTINGS.md](docs/SETTINGS.md).

## Building

CMake 3.21, a C++17 compiler, Ninja and SDL2:

```sh
cmake --preset release && cmake --build --preset release
build/release/laetoli --game-dir <your game>
```

Windows, the tests and the checks every change passes:
[docs/BUILDING.md](docs/BUILDING.md). How the engine is put together:
[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).

## Reporting a bug

Press **F5** where something's wrong. Laetoli saves a report with a
screenshot and the keys pressed, which plays the moment again exactly.
Open an issue and attach it: [CONTRIBUTING.md](CONTRIBUTING.md).

## How it was built

Evidence first, as for Olduvai. The original program was read instruction
by instruction, every finding was written down with its address and a
check, and each routine of this engine is held to checks run against the
original program. Decompilers and guesses are leads, never proof: the program's bytes
and its behaviour are. [docs/METHOD.md](docs/METHOD.md) tells how.

## Supporting the project

Laetoli is a hobby project and free software, and will stay that way. If it
brought your caveman back to life:

| Platform | Link |
|---|---|
| GitHub Sponsors | [github.com/sponsors/ksokolowski](https://github.com/sponsors/ksokolowski) |
| Ko-fi | [ko-fi.com/styledconsole](https://ko-fi.com/styledconsole) |

Sponsoring supports the engine; it doesn't buy the game. It would go first to
signed downloads, so installing needs no workarounds, then to more handhelds
to test on.

## Thank you, Titus

Prehistorik 2 was made by **Titus Interactive** in 1993. This engine is a
thank-you to the people who made it. If it brings back a good memory, buy
the original on GOG and keep their work alive.

It stands on [SDL2](https://libsdl.org), [stb](https://github.com/nothings/stb),
MMPX, OmniScale and the Goldman font
([THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md)). Thanks to their authors
too.

## Legal

- An **independent, from-scratch reimplementation**. It contains no code or
  data from the original game, apart from a few frames of this engine's own
  output in `assets/screenshots/`.
- **You need your own copy of the game**; it is read locally, never
  redistributed.
- Prehistorik 2 © 1993 Titus Interactive; all marks belong to their owners.
  Not affiliated with or endorsed by any rights holder.
- The whole position, the project's name included: [LEGAL.md](LEGAL.md).

## Author and licence

Written by Krzysztof Sokołowski. GPL-3.0-or-later: [LICENSE](LICENSE).
