# Debug hooks

Every development flag and environment variable the program reads. None is needed to play.

Keep it complete. The lists come from `rg -o '"--[a-z-]+"' src/app/options.cpp` and `rg -o '"LAETOLI_[A-Z_]+"' src`.

## Flags that replace a run

| Flag | |
|---|---|
| `--replay FILE` | The keys of a recorded run, played again. Reads settings, writes none. |
| `--key-script WORDS` | A walk by hand. A number's that many passes, and a key's name goes down on one pass and up the next. `+name` only goes down, `-name` only up, and `#2` is that digit's key. A walk ends 60 passes after its last key, so end a wait with a key nothing notices, such as `-f12`. |
| `--replay-hashes FILE` | With either: no window, and a hash of each page to a file. A line starting `m ` had something drawn over it. |
| `--last-shot FILE` | With that: the last page and what's over it, as a PNG. With `enhanced` on in the settings, the page as Enhanced draws it, at its size, without what's over it. |
| `--picture-area WxH` | With `--last-shot` or `--between-shot` and `aspect` `widescreen`: how much of the world the shot shows, in the game's pixels with the status bar, as a window that shape would (466x200 is about 21:9). |
| `--between-shot FILE` | With that and `enhanced` on: the picture smooth motion shows half way from the page before the last to the last, as a PNG. Fails if the last page didn't move. |
| `--scene-check` | With `--replay-hashes`: each level page drawn back from its scene and compared with the page. Says how many differ, and where the first does. |
| `--pickup-trace FILE` | With `--replay-hashes`: each moving pickup on each level page, a line with its place, life, blink, the camera, whether the game drew it, and whether the page gave it to a wider picture's margin (which reaches three tiles past the picture, so that's not always on screen). For a bug report's `keys.jsonl`, it tells a secret's food that went undrawn past the view from one that timed out (198 frames, then 15 blinking). |
| `--record FILE` | The keys of this run, to a file when it ends. |
| `--shot FILE`, `--frames N` | A page by frame number, as a PNG. |
| `--timedemo demo\|window` | How fast the demo's pages go, then what their pictures cost (the `frame stats:` lines, below). Without a window, with `enhanced` on, each page goes through Enhanced's own view, widescreen's in `--picture-area`, with one smooth-motion picture between pages. |
| `--window WxH` | Windows opened are that many pixels of output, on a high-DPI screen too, as a panel that size, and keep it when widescreen is turned on or off. A played run's style is that panel's until the settings name one: 2560x1080 and 640x480 show what a 21:9 screen and a small handheld get. |
| `--frame-stats` | When a run in a window ends: what its pictures cost, to standard error. |

**`frame stats:` lines**, as Olduvai's FrameStats: in a window, the renderer, window and output sizes, refresh and widescreen area; a page's work (every stage's time but the swap's) at the median, at 95% and at worst; each stage a page (reading the layers, composing, uploading, presenting less the swap, and the swap, which with vsync is waiting); upscaling a page and its worst page; how many parts were upscaled, by kind; and what Enhanced keeps upscaled, now and at most, with the process's peak memory. A window's figures are its renderer's: SDL's dummy driver is `software`, and says nothing of a GPU's.

## Traces, for the private gates

`--demo-trace`, `--demo-start`, `--warp-ticks`, `--mix-trace`, `--mix-events`, `--mix-audio`, `--mix-quality`, `--screens-trace`, `--screens-keys`, `--screens-dump`, `--route-trace`, `--route-pickup`, `--route-kind`, `--route-take`, `--ends-trace`.

## Flags that change a run

| Flag | |
|---|---|
| `--checkpoint X,Y` | Where a life comes back, to reach a place by giving one up. |
| `--level N`, `--play game\|demo\|level`, `--camera COL,ROW,FINE` | Where it starts. With no `--play`, the game from its title, or with `--camera` or `--shot`, the level's picture at that camera. |
| `--game-dir PATH` | The game's files, or an install's root. |
| `--version` | Which build, and nothing else. |
| `--at X,Y` | With `--play level`: the level begun with the player at that place, in the game's pixels, as a lost life begins it at its checkpoint. A bug report says where the player was, as this flag. Enemies and bonuses are as at the level's start. |
| `--over-shot FILE` | With `--replay-hashes`: what was last drawn over the page, a menu or the marks, at its own size and with its alpha, as a PNG. In Enhanced that's the HD menu, which `--last-shot` leaves out. |
| `--say-waits` | With `--replay-hashes`: at the end, the longest a page was to stay up and the level the run ended on. |
| `--save-file FILE` | Where a kept level is written and read. A replay or a key script has none unless told one, so its pages are its keys' alone. |
| `--cheats on`, `--cheats off` | Whether the pause menu offers Cheats, and F7 opens them, whatever the setting says. A run with no window has them only with `on`. |
| `--year N` | What the clock says. |
| `-f`, `--fullscreen` | The whole screen from the start, as Alt+Enter gives. A handheld's launcher passes it: most give a program the whole panel anyway, but one that runs a desktop would show a window. |
| `--profile dos\|hd`, `--no-config`, `--save-config` | See `SETTINGS.md`. |

## Environment

| Variable | |
|---|---|
| `LAETOLI_GAME_DATA` | The game files, for tests. They skip without it. |
| `LAETOLI_CD_DATA` | The 1995 CD's copy of them, for the test that holds it to GOG's. It skips without it. |
| `LAETOLI_NO_GUI`, `LAETOLI_FORCE_GUI` | Whether a missing game asks on screen, whatever the terminal says. |
| `LAETOLI_FIRSTRUN_ANSWER` | `locate` or anything else for Quit, in place of the question. |
| `LAETOLI_FIRSTRUN_DIR` | The folder chosen, in place of the picker. |
| `LAETOLI_NO_SEARCH` | Don't look for an install where one's usual. |
| `XDG_CONFIG_HOME`, `XDG_DATA_HOME` | Where settings and reports go, as usual. Every test sets the first. |
