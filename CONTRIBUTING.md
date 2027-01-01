# Contributing

## Reports first

The most useful thing you can send is a bug report. Press **F5** in the game where something's wrong: Laetoli saves a report
with a screenshot, the game's state and the keys pressed so far, which plays the moment again exactly. Open an issue, say
what you expected, and attach the report's folder. The game remembers 1993's behaviour, quirks included, so "the original
does this too" is worth saying when you know it.

## Patches

Laetoli has a **single copyright holder**, so that licences other than the GPL stay possible. So:

- **Patches aren't merged for now.** Reports, evidence and discussion are very welcome.
- If that changes, contributions will need a contributor licence agreement, so the code keeps one licensing authority.

## What the repository may hold

- The engine's own source, build files, CI and tests.
- Format notes and comments in our own words. A comment cites where in the original program something happens, as
  `// cs:37f7`, and says in prose what happens there.
- Test inputs made by hand. **Never bytes from the game's files.**
- Third-party libraries as source, with their licences, listed in [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md).
- A few screenshots of the engine's own output, in `assets/screenshots/` only, under the rules in its README.

It must never hold:

- The game's files, or any part of them.
- Tables copied from the program. The engine reads them from your copy when it runs.
- Disassembly or decompiler text, in any form, comments included.
- Game imagery anywhere else, or any audio.
- AI co-authorship trailers or attributions, in commits or files.

**Knowledge crosses into this repository; content doesn't.** `scripts/check_tree.sh` holds what a machine can check.

Code names formats and techniques generically, never by the original's developer. The game's name appears in user-facing
documents only, and the source doesn't name it: `check_tree.sh` checks that too.

## User-facing words

Messages, menus and help say *prepare*, *index*, *cache*, *decode*, *read*. Never *extract*, *rip*, *dump* or *decompile*.

## The rules the code keeps

- **The game plays as the original did.** Classic and the game's logic are held page for page to the original's own run. A
  change that moves a gated page is a bug until shown otherwise. [docs/METHOD.md](docs/METHOD.md) says how they're held.
- **The frame loop's order is a contract:** [docs/FRAME_LOOP.md](docs/FRAME_LOOP.md).
- **Layers:** `formats`, `core`, `systems`, `presentation`, `app`, each including only from those before it, and the first
  three free of SDL. [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md).
- **No code that asks which level it's in.** A level's behaviour comes from its data, as the original's did.
- **`scripts/gate_local.sh` passes before every commit.** It builds, runs every check and test, and with clang builds again
  with g++. A gate is never edited to make something pass.

## Commits

One person's commits, with no AI trailers. Enable the hooks once per clone:

```sh
git config core.hooksPath scripts/hooks
```

`scripts/check_commit_range.sh` checks the messages on every push.

## The name

"Laetoli" is the project's claimed name ([LEGAL.md](LEGAL.md)). Forks must be renamed.
