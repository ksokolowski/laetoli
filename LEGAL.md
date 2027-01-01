# Legal

What the Laetoli project is and does, in one place. Nothing here is legal advice.

## What Laetoli is, and isn't

- An **independent engine**, written from scratch in C++, for the 1993 game Prehistorik 2.
- **Not** a decompilation, a disassembly or a reconstruction of the original's source code. The engine was written from
  findings about how the original behaves, each checked against the original program: [docs/METHOD.md](docs/METHOD.md) says
  how.
- What the engine needs to know to work with the original's files was learnt by lawful analysis of a legitimately owned copy,
  for interoperability (cf. EU Directive 2009/24/EC, articles 5(3) and 6). The analysis itself isn't part of this project.

## No game content

- The repository and every release contain **no code, music, sound, levels, pictures or data files** from the original
  game, and none will be accepted.
- A machine check on every change (`scripts/check_tree.sh`) holds that: no game files, no tables copied from the program, no
  disassembly text, and no images but the ones below. Tests compare SHA-256 hashes, never pictures.
- The engine reads the game's files from **your** copy, where they are. It never changes, copies or sends them anywhere.

## Screenshots: the one exception

[`assets/screenshots/`](assets/screenshots/README.md) holds a few frames of **this engine** running a legitimately owned
copy, to show what it does. The game's artwork in them belongs to its rights holders, and this project holds no licence to
it. They're few, reduced, and no substitute for the game. A rights holder who wants one removed can open an issue, and it
will be taken down.

## The original game

- Prehistorik 2 © 1993 Titus Interactive. Prehistorik, Titus and related marks belong to their owners.
- Laetoli is **not affiliated with, associated with or endorsed by** any rights holder of the original game.
- To play, you need your own copy, such as [*Prehistorik 1+2* on GOG.com](https://www.gog.com/game/prehistorik_12).

## The project's name

"Laetoli" is this project's name, claimed as a trademark by its author, and the footprints icon
([`assets/icon/`](assets/icon/README.md), the project's own drawing, not the game's) is its mark. The GPL covers the code,
not the name or the mark:

- Forks and derived distributions must use a **different name**, and must not present themselves as Laetoli or as endorsed
  by this project.
- No product or service may be offered under the Laetoli name without the author's written permission.
- Unmodified copies that clearly point back to this repository may keep the name.

## Licence

- Copyright (C) 2026 Krzysztof Sokołowski, the sole copyright holder. Every source file carries its SPDX tag and this notice.
- Code: **GPL-3.0-or-later** ([LICENSE](LICENSE)), binaries included. It grants no rights to the project's name or to any
  other trademark.
- The third-party parts are listed with their licences in [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md); every release
  carries the same texts in a `licenses/` folder.
