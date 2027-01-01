# Screenshots

A few stills of **this engine's own output**, to show in the README what it does. They live here and nowhere else.

## What they are, and aren't

- Frames this engine drew while running a **legitimately owned copy** of the game. The engine ships no game files and no game data.
- The game's artwork in them belongs to its rights holders, and this project holds no licence to it. The frames are here to identify the game and to show the engine: Classic, the HD upscaling, and the wider pictures it adds. They are no substitute for the game: to play, you need your own copy.
- It's established practice, as in [Olduvai](https://github.com/ksokolowski/olduvai): encyclopedias illustrate a game with a reduced screenshot, and stores show gameplay in their listings, the game's own [GOG.com page](https://www.gog.com/game/prehistorik_12) among them.
- **Removal on request.** A rights holder who wants a file here removed can ask, and it will be taken down.
- None of them is part of a release, but for a handheld port's store listing, which shows a screenshot and a cover as every port there does.

## Rules

| Rule | Enforced by |
|---|---|
| Only in this folder, PNG, named in lower case with hyphens | `scripts/check_tree.sh` |
| At most 16 files, each under 300 KB | `scripts/check_tree.sh` |
| The engine's output only: gameplay and the engine's own menus. Never game art by itself: no sprite sheets, tile sets, a bare backdrop or a title picture on its own | review |
| No larger than it needs to be | review |

## The set

| File | What | Size |
|---|---|---|
| `classic-l1.png` | Classic, level 1, at 3× by nearest neighbour | 960×600 |
| `enhanced-widescreen-l1.png` | The same moment in Enhanced: xBRF at 3×, a 16:9 picture (426 by 240 of the world) | 1278×720 |
| `enhanced-ultrawide-l1.png` | The same moment at 32:9: xBRF at 2×, 768 by 216 of the world | 1536×432 |
| `classic-l1-640x480.png` | A handheld port's store screenshot: Classic at 2× with the bars a 4:3 panel shows | 640×480 |
| `enhanced-l1-640x480.png` | Its cover: the same moment in Enhanced filling 4:3, xBRF at 2×, 320 by 240 of the world | 640×480 |

`<style>-<level or screen>[-<detail>].png`, as `classic-l1.png`.

## Making them again

From your own game files, with the settings in a folder of their own so a saved `play.json` can't change what's captured. The moment is the recorded level 1 run's keys up to step 1497, the caveman jumping past a dinosaur:

```sh
R=tests/golden/replay_level1.jsonl
{ head -1 $R; awk -F'[:,}]' '/"step"/ { if ($2 + 0 <= 1497) print }' $R; } > cut.jsonl

mkdir -p cfg/laetoli
echo '{"enhanced":false}' > cfg/laetoli/play.json
XDG_CONFIG_HOME=$PWD/cfg laetoli --game-dir <your game> --replay cut.jsonl --replay-hashes /dev/null --last-shot classic.png

echo '{"enhanced":true,"aspect":"widescreen","hd_profile":"xbrf","render_scale":3}' > cfg/laetoli/play.json
XDG_CONFIG_HOME=$PWD/cfg laetoli --game-dir <your game> --replay cut.jsonl --replay-hashes /dev/null --last-shot wide.png --picture-area 426x240
```

For the 32:9 one, `render_scale` 2 and `--picture-area 768x216`. For the 4:3 cover, `render_scale` 2 and `--picture-area 320x240`. The store screenshot is `classic.png` at 200%, centred on 640 by 480 of black: `magick classic.png -filter point -resize 640x400 -background black -gravity center -extent 640x480 -colors 17 -dither None PNG8:classic-l1-640x480.png`.

### Then make them small, and keep them PNG

Pixel art is JPEG's worst case. As Olduvai found:

- **Classic** has the level's 16 colours at most, so a palette PNG of exactly those is lossless: scale by nearest neighbour, then `magick classic.png -filter point -resize 300% -colors 16 -dither None classic-l1.png`. Check nothing changed with `magick compare -metric AE`; it says 0.
- **Enhanced** blends neighbours into thousands of colours. 256 without dithering can't be told from it: `magick wide.png -alpha off -colors 256 -dither None enhanced-widescreen-l1.png` measured 53 dB PSNR against the original, at about 110 KB from 3.5 MB.
