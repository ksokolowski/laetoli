# Security

Laetoli's main work is reading files the player supplies: the game's packed files (`.SQZ`, in three packings) and music
(`.TRK`), and its own saves and settings. Those files can come from old disks or downloads of unknown origin, so the readers
are treated as taking untrusted input: they're fuzzed (`cmake --preset fuzz`, libFuzzer, and `scripts/fuzz_smoke.sh`), and
the tests also run under AddressSanitizer and UndefinedBehaviorSanitizer (`cmake --preset asan`).

## Reporting a vulnerability

If you find a memory-safety or other security problem, a crafted file that crashes the engine for example, please report it
**privately**, by GitHub's *Report a vulnerability* (the Security tab), rather than in a public issue.

Only the latest release gets fixes. It's a hobby project with no bounty, but every report is read and credited.
