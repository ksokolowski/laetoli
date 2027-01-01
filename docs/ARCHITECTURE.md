# Architecture

Laetoli is the original game's logic, in C++, run one frame at a time over a model of the machine it ran on, with everything a
modern player sees and touches around it. The logic is the same in Classic and Enhanced; only what's drawn from it differs.

## Layers

`src/` has five layers. Each includes only from the ones before it, and the first three don't touch SDL.
`scripts/check_layers.sh` holds both.

| Layer | What's in it |
|---|---|
| `formats` | Reading the game's packed files (three packings) and the engine's own save coder. Bytes in, bytes out. |
| `core` | The state a frame reads and writes, the machine's video memory and timer, the random numbers, the game's files once read, and the names of places the program keeps shared values. |
| `systems` | The game: the player, enemies, bosses, pickups, platforms, warps, the camera, drawing the view, the screens between levels, sound's commands, and the frame loop that runs them in order. |
| `presentation` | Turning a page into a picture: the upscalers, the layered Enhanced picture, smooth motion, HD text, colours, the menus, input and sound output. |
| `app` | The program: options, settings, finding the game, the play loop, saves, bug reports, replays and the tools the tests call. |

## A frame

`systems::run_frame` is the program's main loop as a list of phases, in the original's order:
[FRAME_LOOP.md](FRAME_LOOP.md). The order is a contract, held by `scripts/check_frame_loop.py`: each phase reads what the last
left, and the random numbers are drawn in that order, so moving one changes the game.

The logic runs on the original's timer, about 20 steps a second. It draws into a model of the VGA card's memory, in its
planes and pages, as the original did. Classic shows that page, scaled by whole pixels.

## Classic and Enhanced

Enhanced never changes the logic. As the frame draws, it also keeps a **scene**: each tile and sprite and its place in the
world, the status bar's values, the particles. `presentation` draws the Enhanced picture from the scene: the background in
chunks, each upscaled once and kept, the sprites upscaled once a frame of art, the bar in HD text, and wider than 320 pixels
from the level's own map. Smooth motion places the camera and the sprites between logic steps at the display's rate.

A check holds the seam: the scene drawn back at 320 equals the Classic page byte for byte, on every page of the demo, walks
to each boss fight, and warps through levels (`tests/scene.sh`). The one option that changes play, *Enemies spawn: Wider*, is marked so, kept off in the demo and every test, and
recorded in a run's keys so a replay applies it.

## Replays and hashes

Every run can be recorded as its keys, steps and settings (`--record`), and played again to the same pages (`--replay`). A
bug report, F5, holds such a record. `--replay-hashes` writes a hash of each page shown; the tests compare those with hashes
known to be the original's. [DEBUG_HOOKS.md](DEBUG_HOOKS.md) lists every flag and variable.

## Settings

One flat JSON file, read at start and written when the player applies a change: [SETTINGS.md](SETTINGS.md).
