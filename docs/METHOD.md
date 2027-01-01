# How Laetoli was built

Laetoli wasn't written by watching the game and guessing. Each routine of the engine was written from a reading of the
original program and then checked against the original program itself, run. This page describes that method. It holds no
game content: it describes process.

The engine is an independent reimplementation, not a decompilation, a disassembly or a reconstruction of the original's
source. The analysis was done on a legitimately owned copy, to learn how the engine must behave to work with the original's
files, for interoperability (cf. EU Directive 2009/24/EC, articles 5(3) and 6). Its working material, the annotated reading
of the program, the captured states and the emulator harness, is kept private by design, by the same rule that keeps it out of
this repository.

## The rule

**The program's bytes and its behaviour when run are the truth.** Not a decompiler's output, not memory of how the game
should behave, not another port. Each value in the engine traces to a place in the original program, and the source cites
it, as `// cs:37f7`, with what happens there in plain words.

So **the engine keeps the original's quirks.** A version that fixes them is a different game. Where Laetoli departs on
purpose, an option a player chooses, it says so, and the game's own run stays as it was.

Decompilers are leads, never evidence. A reading becomes a finding only with an address and a check that could have failed.

## Three checks, each against the original

1. **The reading reassembles.** The program was read into annotated source that an assembler turns back into the original's
   exact bytes. Every name and comment added since is checked the same way, so the reading can't drift from the program.
2. **Each routine, from the same state.** States were captured from the original in real play. The original's routine runs
   on each in an emulator, with a small model of the VGA card and the timer, and the engine's routine runs on the same state.
   Every byte either should change must come out the same. A path no captured state reaches is listed, and given a state by
   hand.
3. **Whole runs, page for page.** The original runs under an emulator that replays keys exactly, and each page it shows is
   hashed. The engine, given the same keys, must show the same pages. That's done for the attract demo, for every level from
   its start, for the screens between levels and the end, for each way out of a level, and for the mixer's output.

Most of the third check's results ship here: the hashes the original's runs gave for the demo, each level, the screens and the
ways out are in `tests/`, so `ctest` holds the engine to the original with no emulator and no game content, only your copy's
files.

## The player's memory

The author's memory of playing the original is evidence. "The original doesn't do that" sends the code back to be read again,
not argued with. Recorded play of the original is evidence too, though not proof: the program is.

## No fix without a mechanism

A bug is fixed when the instruction that causes the behaviour is named, in the original or in the engine. If it can't be
named, what's ruled out is written down and the work stops there, rather than guessing a fix that happens to make a test
pass. And a check is never changed to let something through.
