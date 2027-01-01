# Settings

Most players never touch this file: *Options* in the game writes it. This page is the reference for what it can hold.

## Where, and who wins

`play.json`, a flat JSON object, at `~/.config/laetoli/play.json` on Linux and macOS and `%APPDATA%\laetoli\play.json` on Windows (`$XDG_CONFIG_HOME` honoured on all three).

Lowest first: the defaults, `play.json`, `--profile`, then the other command-line flags. Deleting the file returns to the defaults.

**The style on a first run is the screen's.** Until `play.json` names one (`enhanced`), a game played in a window starts in
Enhanced with xBRF at ×2 and *Widescreen* where the screen is 600 lines or taller and the machine has four cores, and in Classic otherwise. The
slowest handheld measured with such a panel, a Powkiddy A12 at 1024 by 600, plays it inside a display frame; a 640 by 480
handheld starts in Classic, at *4:3* as on any screen narrower than 16:10, as Olduvai's does. Choosing a style in *Options* writes it, and from then on the file's is used. Replays, timedemos and
`--no-config` use the defaults below. What the program doesn't know stays in the file when it writes it, and a value it can't read counts as the default, and stays until it's changed.

| Flag | |
|---|---|
| `--no-config` | The file is neither read nor written, this run. |
| `--profile dos`, `--profile hd` | This run's style, whatever the file says. `dos` is Classic in the game's shape; `hd` is Enhanced as a first run has it, xBRF at ×2 and *Widescreen*. The names are Olduvai's. None of it goes in the file, unless you change it in *Options* during the run. |
| `--save-config` | The flags that are settings too (`--game-dir`, `--cheats`, `--year`, `--profile`) go in the file. |

A replay of a recorded run reads the file for its window and sound, and never writes it.

## Options

A change is heard at once and kept only on *Apply*. Leaving Options with something changed asks: *Apply*, *Discard*, or Esc to go back and keep editing.

## Picture

| Key | Values | |
|---|---|---|
| `enhanced` | `false` (default), `true` | *Options, Style*: Classic is the original's picture. Enhanced upscales it. Instant, and never in a replay or a gate. |
| `hd_profile` | `native`, `retro`, `smooth`, `eagle`, `xbrf`, `mmpx`, `omniscale` (default) | Enhanced's upscaler: off, nearest, Scale2x/3x, Eagle, xBRF, MMPX, OmniScale. xBRF is the engine's own, written in a clean room from xBRZ's behaviour, and gives the same pictures. |
| `render_scale` | `2` to `6`, default `4` | Past `4` only xBRF and OmniScale have scalers of their own; the others stop at their largest. *Options, Video* says what runs. |
| `aspect` | `keep` (default), `4:3`, `stretch`, `widescreen` | *Options, Video, Picture*. *Game's shape* is the game's 320 by 200 with square pixels, Classic's by whole numbers. *4:3* shows it as the original's 4:3 screen did, each pixel 1.2 times as tall as wide: Classic's by whole numbers of 320 by 240, so a 640 by 480 panel is filled; its rows are 2 or 3 of the panel's at ×2. *Stretch* fills the window. Each gives a window its shape, but *Stretch*, which keeps the window's. *Widescreen* is Enhanced's, and shows the game's shape in Classic. *Widescreen* fills the window, or the screen, with the level's map around the game's view: at the largest whole scale the game's 320 by 200 fits, up to 768 by 344 of its pixels; where that would be more, at the scale that keeps the screen filled, so a 32:9 or a square screen has no bars. The picture moves along to stay on the map, as a bigger screen's camera would, so at a level's start the extra is on the right. Only past the map, where it's smaller than the screen, is black. Turning it on gives a window the desktop's shape. By itself nothing changes in the game: no enemy appears before the original's 320 would show it. |
| `backdrop_fill` | `recipes` (default), `mirror` | Enhanced only, *Options, Video, Backdrop*. What a picture bigger than the game's shows past the level's backdrop, which the game never draws. *Made to fit* uses a recipe chosen for each level's backdrop, and for some places in a level: above an open sky, more sky. *Mirrored* mirrors the backdrop at every edge, as before. For tuning, any recipe's own name in `play.json` also works and shows that recipe everywhere. |
| `spawn_view` | `game` (default), `picture` | Enhanced only, *Options, Video, Enemies spawn*. With *Picture* at *Widescreen*, *Wider* lets an enemy come in as soon as the wider picture shows it, as blues' bigger screen does. Either way the picture's margin shows everything the game has there: enemies, bonuses, food and platforms, which the game itself draws only inside its 320. It changes play, so the original's demo and every gate use *Game's view*. A replay uses the view its run was recorded with, whatever the window's size. |
| `smooth_motion` | `true` (default), `false` | Enhanced only. Pictures between the game's pages at the display's rate, the view and sprites moving smoothly. The picture is up to a page behind the game. |

Olduvai's names and defaults, so a player of both finds them alike.

## Sound

| Key | Values | |
|---|---|---|
| `audio` | `hq` (default), `faithful`, `off` | The game has one sound engine, its own MOD player on digital samples. *High* renders its notes from the full samples, in stereo. *Original* is the stream it sent the card, at 8.4 kHz. |
| `music_volume` | `0` to `100`, default `100` | |
| `sfx_volume` | `0` to `100`, default `100` | |
| `stereo` | `0` to `100`, default `50` | How far apart an Amiga's left and right voices are. `0` is mono, as a card plays it. |

An effect takes the music's fourth voice while it plays, as in the original, whatever the volumes. *Original* is one mixed stream, so only `music_volume` moves it, effects with it.

## Keys

`key_left`, `key_right`, `key_up`, `key_down`, `key_attack`, `key_centre`, `key_pause`, `key_give_up`, `key_end_game`, `key_quit`, `key_report`, `key_cheats`, `key_quicksave` (F6), `key_quickload` (F9): up to two key names each, as `"Left,L"`. `key_quit` opens the menu. The menu itself always answers to the arrows, Enter and Esc, whatever these say.

## Controls

In *Options, Controls, Keyboard*, Enter makes a slot listen for 5 seconds. Esc gives up, and Delete or Backspace empties a second slot. A key another action holds swaps with what the slot had.

## Gamepad

Any pad SDL knows is read, the first one found. Its d-pad and left stick move. Buttons are SDL's names by position, as pads print different letters: `a` bottom, `b` right, `x` left, `y` top, `leftshoulder`, `rightshoulder`, `lefttrigger`, `righttrigger`, `back` (Select), `start`, `leftstick`, `rightstick`. Each setting takes up to two, as `"a,y"`.

*Options, Controls, Gamepad* sets the first five. Its *Layout* is a view of them, not a setting: Xbox is the defaults, Nintendo has jump and pick on the right button and attack and back on the bottom one, and anything else reads as Custom. Enter on a row makes a slot listen for a button for 5 seconds; a button jump, attack or the menu holds changes places with it, pick follows jump, and back may share attack's. Select is the modifier, and isn't a row's to take.

| Key | Default | |
|---|---|---|
| `pad_jump` | `a` | Jump. Up on the d-pad jumps too. |
| `pad_attack` | `x` | Attack, and start from the title. |
| `pad_pause` | none | The game's own pause, P. |
| `pad_menu` | `start` | The menu; in a menu, back. |
| `pad_confirm` | `a` | Pick, in menus. |
| `pad_back` | `b` | Back, in menus. |
| `pad_modifier` | `back` | Held, the buttons are the shortcuts below. With Start it's left to a handheld's firmware, which quits. |
| `pad_cheats` | `y` | With the modifier: the cheats. |
| `pad_report` | `x` | With the modifier: a bug report. |
| `pad_quicksave` | `rightshoulder` | With the modifier: keep the level as it is. |
| `pad_quickload` | `leftshoulder` | With the modifier: go back to it. |
| `pad_deadzone` | `8000` | How far the stick must lean, of 32767; 1000 to 30000. |

## The save

F6, or Save in the pause menu, keeps the level exactly as it is and writes it to `saves/quicksave.sav` beside `play.json`. F9, Load, or Continue in the title's menu goes back to it. There is one save, of some 22 KB, packed by the engine's own coder. A save from an earlier version isn't read. A file from another version of the engine, or one that's damaged, isn't loaded, and Load says it can't read the save.

## Other

| Key | Values | |
|---|---|---|
| `game_dir` | a folder | Where your game files are. Written when the game asks for them on a first run. An install's root works. |
| `cheats` | `on`, `off` | The pause menu offers Cheats, and F7 opens them. On unless it says `off`. |
| `year` | a year | What the clock says. From 1996 the game shows its year screen, as the original does. |
