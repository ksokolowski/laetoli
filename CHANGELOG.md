# Changelog

Changes a player would notice. Versions stay at 0.x until Classic reaches 1.0, and follow semantic versioning from then on. Each version is tagged `vX.Y.Z`.

## 0.5.0, 2027-01-01

**The first public beta.** Laetoli is a new engine for *Prehistorik 2*, the 1993 platform game, and a sibling of
[Olduvai](https://github.com/ksokolowski/olduvai), which does the same for the first game. You bring the game's files; it plays
them on Windows, macOS, Linux and Linux handhelds.

The whole game is there, from its title to its end: sixteen levels, their bosses, the map, the warps and secret routes, the castle
and the credits. Each level's start is held to the original program page for page, colours included. It's a beta because few
people have played it yet, on few machines. That's where you come in.

### What you get

- **Classic:** the game as it was, 320 by 200 in 16 colours, at its own pace, quirks included.
- **Enhanced,** one switch away in *Options, Style*: the same game with its art redrawn as clean curves, smooth motion, and
  widescreen that shows more of the level, up to 32:9.
- **The game's own music and effects,** as its sound card played them or in high quality.
- **Gamepads, remappable keys, quicksave** (F6 keeps, F9 goes back), and cheats for the hard bits.

### How to help

Play it, and press **F5** where something looks, sounds or feels wrong. That saves a report: a screenshot, the game's state and
the keys you pressed, which play the moment again exactly. Then
[open an issue](https://github.com/ksokolowski/laetoli/issues), say what you expected, and attach the report's folder:

- Windows: `%LOCALAPPDATA%\laetoli\reports`
- macOS and Linux: `~/.local/share/laetoli/reports`

Most useful now:

- **a whole game in Classic** (*Options, Style*, or start with `--profile dos`), above all the bosses and the secret routes;
- **your own memory of the original:** "it didn't do that" is worth a report;
- **handhelds with a 640x480 or a square screen,** which nobody has tried yet;
- **Enhanced on unusual screens:** ultrawide, square, or faster than 60 Hz.

### Known issues

**The game's files**

- **GOG's release and Titus's 1995 CD are the copies tested.** Both are the original DOS game. Another DOS copy works if its
  `PRE2.SQZ` is the same file as one of theirs, but none has been tested. If yours is refused, please open an issue and say where
  your copy comes from, but don't attach the game's files.

**Playing**

- **There's one save, and it may not outlive an update.** A later version can refuse a save from this one. The menu on Esc can
  start you at any level, so you won't lose more than the level you were in.
- **A password you wrote down in the 1990s may not work.** The original made them from the PC it ran on. Laetoli always uses the
  same set, so its passwords work on every machine it runs on.
- **If the game stops and its window's title says "not written yet",** it met a case the engine doesn't handle. None is known. It
  saves a report by itself: please send it.

**Sound**

- Only the digital sound is there. The original's sound for a PC speaker or an AdLib card isn't.

**Enhanced**

- With smooth motion, the picture runs up to one of the game's steps behind, about 40 ms. Set *Motion* to
  *Page by page* in *Options, Video*, or play in Classic, for the quickest response.
- On a square or 4:3 screen, level 15 shows some of the ending's text below the level as it starts.
- Words made of bonuses, such as level 1's *WELL DONE!*, keep the game's own letters rather than the sharp face.
- There's no CRT look yet.

**Handhelds**

- Played on a Powkiddy A12 and A13 and a TrimUI Smart Pro. Installing through PortMaster has been tried on the A13 only, and it
  isn't in PortMaster's own list yet: install the zip by hand.
- On a small handheld a level's first picture can take a moment, about a tenth of a second.

**Everywhere**

- The downloads aren't signed, so macOS and Windows warn the first time. [SIGNING.md](SIGNING.md) says how to open them.
- The menus are in English only.

### Changes since 0.4.0

Earlier versions weren't public. For anyone reading this as their first, the rest is history: what changed since the last
private one.

### Classic

- **Added: the picture's shape, *Options, Video, Picture*: 4:3 and Stretch, besides the game's shape and Enhanced's Widescreen.**
  4:3 shows the game as the original's 4:3 screen did, each pixel 1.2 times as tall as wide, in Classic by whole numbers of 320 by
  240, so a 640 by 480 handheld is filled. Stretch fills the window. A window takes the shape chosen. A first run on a screen
  narrower than 16:10 that starts in Classic starts at 4:3, as Olduvai does.
- **Fixed: on level 6, going up past the top of the screen costs a life, as in the original.** Where the level holds its view still,
  the original takes a life from a player above the screen's top; the engine let them go on out of sight.
- **Fixed: a key acts a page sooner, as in the original.** The engine read the keys before waiting out a page, so a press waited a
  whole page more than the original made it wait, about 40 ms in a level. Measured from press to picture on a Mac: 62 ms on average
  before, 22 now; the original's own is 27 to its flip.

### Enhanced

- **Changed: above an open sky, a tall picture shows more sky.** On a square or tall screen, the backdrop was mirrored upward past
  its top, so level 1's clouds showed twice with its mountains upside down over them. A backdrop whose top row is plain sky now
  carries that sky on up. The cave is mirrored as before.
- **Added: Video's *Backdrop*, how Enhanced fills past the game's backdrop.** *Made to fit* uses a recipe for each level's picture;
  *Mirrored* mirrors it at every edge, as before.
- **Changed: in the forest's levels, a tall picture darkens the trees mirrored above and below the backdrop.** Levels 4 to 6 showed
  their treetops met upside down at full brightness; past the backdrop they now show at 60%, so they read as shade under the canopy.
- **Fixed: no black band below the forest's backdrop on a tall picture.** Its last 24 rows are black, under the game's bar, and
  were shown, then mirrored; below the backdrop the trees are now mirrored from the last row the game shows.
- **Fixed: in widescreen, what's in the margins goes behind the foliage in front, as in the game's view.** An enemy or bonus past
  the game's 320 stood in front of trees and leaves that hide it inside the view, such as level 4's big tree. So does the part of
  one standing across the view's edge, which showed in front of the foliage just past it.
- **Fixed: no blue band below the backdrop of levels 11 to 13 on a tall picture.** Its last 24 rows are plain sky blue, under the
  game's bar, and were shown, then mirrored; below the backdrop the feast is now mirrored from the last row the game shows, at 60%
  as in the forest.
- **Fixed: with smooth motion, a move shows a refresh sooner, and evenly.** A page's first picture showed its sprites where the page
  before had them, and on a handheld the pictures between pages were drawn a refresh behind when they were seen, so a move stood
  nearly still for a refresh after a page began. Each picture now shows things where they are when it's seen. On a Powkiddy A13, a
  press's first visible movement came 55 ms after it on average; now 38.
- **Fixed: with smooth motion on a handheld, motion no longer stutters where a page begins.** About three times a second a refresh
  showed the picture before it again: the engine stopped drawing pictures between pages too soon for the page's own to be ready, and
  a page's first picture was sometimes a refresh ahead of the pictures round it. Now a picture fills that refresh, and every page's
  first picture is placed alike. On a Powkiddy A13, refreshes that move things evenly went from 64% to 94%, with no added lag.

### Starting and loading

- **Added: the game from Titus's 1995 CD, *10 Awesome Games*, plays too,** the same as GOG's. Only GOG's was taken before.
- **Added: the game's files are found under names in lower case, and in a `PREH2` folder copied whole.**
- **Added: `--profile dos` and `--profile hd`, Classic or Enhanced for one run.** The saved settings stay as they are. Olduvai has
  the same names.
- **Changed: when Laetoli has to stop, it says why on screen as well,** where it was started by a click and no terminal shows its
  messages. It no longer blames the game's files for a mistake that isn't theirs.
- **Changed: loading a save this version can't read says so,** where it said "Nothing saved".
- **Fixed: the window's title reads just "Laetoli" on the title screen and in its demo,** where it named level 1. In a game it
  names the level, as before.
- **Changed: the mouse's pointer is hidden over the game from its first picture,** where it showed for about 2 s first.
  Moving the mouse shows it, and it hides again 1.5 s after it stops.

### Handhelds

- **Fixed: a menu could freeze the picture.** On a slow handheld, a menu that took nearly a page's time to draw, as *Video* did on a
  Powkiddy A13, was drawn again and again and never shown, so the picture stood still; Start on the title seemed to do nothing for
  the same reason. A page is now never left unshown twice in a row.
- **Changed: the pad starts in Olduvai's handheld layout under PortMaster.** A (right) jumps and picks, B (bottom) attacks and goes
  back, Start opens the menu. A mapping chosen in *Options, Controls, Gamepad* is kept.

### Downloads

- **Changed: a first run picks its style by the screen.** Enhanced with xBRF at ×2 and widescreen on a screen 600 lines or taller
  with four cores, as a desktop or a 1024x600 or 720x720 handheld has; Classic on a 640x480 handheld. Once a style is chosen in
  *Options*, that one is kept.
- **Changed: the first run asks as Olduvai's does.** With no game files found it offers *Locate game folder*, *Get the game (GOG)*
  and *Quit*, then asks Classic or Enhanced. Where no box can be shown, as on a handheld, the same is said on a page of its own,
  closed by any button, rather than nothing at all.

- **Added: downloads for Windows, macOS and Linux.** A zip with `laetoli.exe` for Windows, one app for both kinds of Mac in a dmg
  (macOS 11 and later), and an AppImage for Linux that runs on Ubuntu 22.04 and newer and can update itself. SIGNING.md says how
  to open them, as they aren't signed.
- **Fixed: on Windows, a user name or game folder with letters past ASCII, such as `C:\Users\Łukasz`, works.** Settings, saves and
  the game's files are read and written there; before, such a path was mangled. `laetoli.exe` has its icon and version as well.

## 0.4.0, 2026-11-22

Windows, built with Visual Studio and played page for page as elsewhere. Saves packed by the engine's own coder, the same bytes on
every machine, and the program a quarter smaller; a save from 0.3.0 isn't read. Enhanced quicker on a small handheld.

### Saves

- **Changed: saves are packed by the engine's own coder, and the program is a quarter smaller.** It packs them as small as before, about 22 KB, without the compression library that made up some 500 KB of the program. The same game saves to the same bytes on every machine, where a few bytes were whatever memory held. A save written by an earlier version isn't read: start the level again and save.

### Windows

- **Added: Windows.** The engine builds with Visual Studio and plays on Windows as it does on macOS and Linux, page for page. Its
  settings are kept in `%APPDATA%\laetoli`, its bug reports in `%LOCALAPPDATA%\laetoli`, and a game folder not found in
  `C:\GOG Games` is asked for in Windows' own folder dialog. There's no Windows download yet.

### Handhelds

- **Changed: Enhanced draws a page in less time on a small handheld.** The handheld builds copy, clear and compare memory with the system's own routines, which a handheld's system tunes for its chip, rather than the compiler's plainer ones built in: on a Powkiddy A12, putting a page of the demo together takes about a fifth less, 6.4 ms to 5.0. The pictures are the same.

## 0.3.0, 2026-11-20

Gamepads, quicksave and more cheats. Enhanced has colours of its own and sharp text in the bar and the summary, fills every shape of
screen, and keeps the game's speed on a small handheld such as the Powkiddy A12.

### Enhanced

- **Fixed: the title, the intro and the other still screens are quick again on a small handheld in widescreen.** The blurred sides round a still screen were made again at every step of a fade, full size and on one core: on a Powkiddy A12 the intro ran at about a third of its speed. They're now made at a quarter of the size, which looks the same blurred, only when the screen's colours change, and the colours' own steps cost less too. A still screen is also upscaled again only when its colours change, not at every write to the palette that changes none, which the intro's fades do often. And while the title's screens fade, the picture is upscaled once in the fade's full colours and each step drawn again from it in the step's, rather than upscaled at every step. On the A12 the intro's steps in 30 s went from 440 to about 1980 in widescreen, and from 1250 to about 1980 in the game's own aspect, where Classic makes 2065.
- **Added: Enhanced's colours.** Video has four new settings, all on by default in Enhanced, and each can be set back to the game's own: *Dither* smooths the art's checkerboard and striped dither into the colour it stands for (*Smoothed*, or *Smoothed more*, which takes in the patches' edges too and isn't the default); *Colour range* *Full* spreads the game's colours to the screen's full range, so its white is white rather than a shade under; *Colours* *Vivid* makes them more saturated, with a little more contrast; and *Sky* *Gradient* darkens a level's sky towards the top. The level's art is mostly hand-shaded, so the dither is in a few places, such as the forests' canopies. Classic is unchanged.
- **Changed: the scores and words that rise from the action are in the sharp face.** `100` to `100.000`, `x2` to `x8`, `YUCK!!`, `EXTRA!`, `SUPER!`, `YEAH!` and the `UP` of an extra life are drawn in the status bar's bold face, each character where the game's own is and in its colours, so they change from level to level as the game's do. The extra life keeps the hero's face as a picture. They are made one a page as a level begins, so the first one shown costs a slow handheld no frame, and their outlines, as all the sharp text's, are made about ten times faster. The status bar's sharp letters and digits are made once, as its first picture is, and kept, so a score changing no longer costs a slow handheld a frame.
- **Fixed: the picture no longer jumps in size at a warp, a lost life, a level's start or leaving a level.** In a wide or tall window the black bands closing and the view opening from the middle were drawn on the game's own 320 by 200 page, so for half a second the picture grew, with bars at its sides. They're drawn on the whole wider picture now, as far across it as the game's are across its own, and with smooth motion on they move at the display's rate rather than in the game's jumps of 10 rows and 16 pixels.
- **Fixed: widescreen's margin shows the game's sprites with the game's own spawn too.** An animal walking off the game's 320, or one waiting past it, vanished from the wider picture while the game still had it, in the demo and with Enemies spawn: Game's view; only Wider showed it. Now every widescreen picture draws what the game has in its margin, and play is unchanged.
- **Changed: the Beginner, Expert and password screen fills a tall window.** On a screen taller than 16:9, such as 16:10, 4:3 or a square handheld, its pattern goes on above and below the words rather than leaving black bands, and on a square screen its 320 meet the sides.
- **Changed: the chase before the demo is smooth.** The caveman and the animals move between the game's steps at the display's rate, drawn with the same sprite pictures and colours as in a level: red mouths where the title's own colours made them blue.
- **Changed: the still screens fill a wide or tall window.** The publisher's logo, the intro, the title, the screen before the demo, the castle and the end go to the window's edges rather than sitting between black bars, with nothing of the picture cut: where an edge of the picture is one colour, that colour goes on; otherwise what's round it is the picture enlarged, blurred and darkened. They're as big as the window lets them be whole: on a square screen such as 720 by 720 they meet its sides, and on 16:10 they fill it.
- **Changed: widescreen fills 32:9 and square screens.** Up to 768 by 344 of the world, from 560 by 344, so a 32:9 monitor has no bars at the sides; and a square handheld's screen is filled with 344 by 344 of it rather than showing the game at its own size with bands above and below. Every other shape shows what it did.
- **Changed: with Enemies spawn: Wider, the margin shows what's there.** Enemies, bonuses such as an extra life, food and platforms past the game's 320 are drawn in the wider picture, rather than appearing only once the camera reaches them.
- **Changed: full resolution on high-DPI screens.** On a Mac with a scaled Retina or 4K display, the picture and the HD text are drawn at the screen's own pixels rather than at half and doubled by the system, so render scales past 2 show their detail. Classic looks as it did.
- **Changed: a taller picture's rows over the map's top are dressed.** Where the map ends at the top of the view, as in level 1's caves, a screen taller than the game's 200 rows showed the top row of rock repeated, with a staircase where it met the sky. The rock now goes on in its own pattern and its edge slopes on.
- **Changed: Enhanced keeps to the memory the machine has.** The upscaled parts of a level it keeps are held to a quarter of the free memory, between 24 and 96 MB, and the ones longest unused go first; before, it kept up to 1,024 pieces whatever their size and then dropped them all at once, which at render scale 3 was more than a small handheld has. Everything it holds for a level counts in that, the picture itself, its bar and backdrop and the second picture made while the lights change, which had a budget of its own; and the pictures of the map, the summary, a close-in or a wipe are let go a second after a level is back on screen rather than kept to the end of the run.
- **Changed: Enhanced asks less of a small handheld.** A level's tiles and backdrop are read once and kept rather than read again for every page, and a page that shows several new pieces of the level upscales them on all the processor's cores at once. On a Powkiddy A12 a page's work went from about 8 ms to about 4. A sprite seen for the first time is read from a scratch page kept for it, only its own pixels, rather than from two new pages read whole: on the A12, a tenth of a millisecond rather than four. What's kept is checked against the game's memory eight bytes at a time, where the handheld build compared a byte at a time. On a 32-bit handheld whose processor divides in hardware, as the A12's does, xBRF runs a copy of itself built to use it, which takes about a seventh off its upscaling; the same build still runs on older processors without it. The pictures are the same.
- **Changed: steadier scrolling, and the picture's very edge.** Each piece of a level's background is now upscaled once, whole, rather than again as each column of it scrolls into the picture, which takes about a quarter off the slowest pages of a scroll on a small handheld. The pieces just past the picture's edges are upscaled in the time a frame leaves spare, so most are made when the view scrolls onto them, and so are the frames the sprites on screen are likeliest to show next: on a Powkiddy A12, about two fifths fewer of the demo's frames are slow to draw, and the slowest, eight or nine in two minutes, are down to one or two. Two things look different, both past the game's own view or at the picture's outermost pixel or two: a smoothing scaler's edge is worked out from the level beyond it rather than from black, and a bush at the edge the picture is scrolling away from moves in step with the others rather than a frame behind.
- **Changed: the lights going out no longer slow the game on a small handheld.** When a switch darkens a level, or lights it again, the colours move a step a page for about a second. Enhanced upscaled the whole picture again at every step, which on a Powkiddy A12 ran the game at a fifth of its speed while it lasted. It now keeps the picture in the colours the change starts from and in those it ends at, and moves each pixel between the two. The picture in the colours ahead is made a few pieces a page rather than all at the moment the switch is taken. The picture before and after is the same; during the change, smoothed edges differ slightly from before.

- **Changed: the level summary's words and numbers are in the sharp face.** Each letter and digit sits where the game's own does and takes its colours, in the status bar's own bold weight and dark edge; one a falling bonus is passing over stays the game's own for that moment. They are drawn over only the part of the picture round them, so on a Powkiddy A12 the summary keeps the game's speed rather than running about a tenth slow.
- **Fixed: the status bar keeps its sharp text through a lost life.** While the screen closed and opened again, the bar went back to the game's own pixel letters and digits.
- **Changed: game over's picture rises smoothly, and fills widescreen.** It rose a row at a time; it now goes at the display's rate behind the letters, with the screen's own black at its sides in widescreen. Its status bar is a level's: the sharp text, and in widescreen its edges carried to the sides.
- **Changed: a level's end closes in on the level's own picture.** The circle is drawn smooth at the picture's resolution and shrinks at the display's rate; in widescreen the margins close too, rather than the picture narrowing to the game's 320; and the status bar keeps its sharp text until the circle covers it. The walk in, the summary and the walk out stay as wide as the level was, on black, and in widescreen the friends come in and go off through its sides, as does the player leaving.
- **Changed: the map and the Beginner, Expert and password screen scroll at the display's rate.** Each moved a step for each of the original's screen refreshes; on a faster display they now move between those steps too. The map is upscaled once rather than every step, which also costs less on a handheld.
- **Fixed: the map and the screens the original moves 70 times a second keep its speed on a 60 Hz screen.** A handheld's 60 Hz display held them to one step a refresh, 14% slow. A page is now left unshown when the display can't take it in time, and in Enhanced each picture is drawn where the scroll is at the moment it's shown, so the movement stays even. Faster displays show every page as before.
- **Changed: the Beginner, Expert and password screen fills widescreen.** Its pattern goes on to either side, with the words where they were.
- **Fixed: the cheats' marks for secrets and warps move with the picture.** As the view scrolled, the marks jumped a whole step ahead and the picture slid after them, so they sat off their places and flickered while walking. They're now drawn where each picture of the move has the view.
- **Changed: the map between levels uses the whole picture.** It's drawn from the map's whole image, so widescreen shows more of it on either side of the game's view, and its right edge shows the map rather than a black band.
- **Fixed: bonuses past the game's view keep bobbing in the wider picture.** With Enemies spawn: Wider, a bonus such as a letter of level 1's WELL DONE! stood still once it left the game's own 320 pixels, as the game only moves what it lists. It now goes on moving there, and the game's own state is as it was.

### Classic

- **Fixed: the attract demo keeps the title's music.** The map before it played its own and the demo then began the title's again; the original starts no music while its demo runs, so the title's plays on through both.
- **Fixed: starting from the title with Enter, Space or a pad's button skipped the choice of Beginner or Expert.** The key that started the game was still down when the choice was asked, and that screen takes a held key as the answer, so Beginner was always taken. A key held from the title now counts only once it's been let go.
- **Fixed: the Beginner, Expert and password screen had a stray column at its right edge,** as the map did. The original shows 312 of the 320 pixels there too, so the last eight are now the screen's dark blue.
- **Fixed: the map between levels had a stray column at its right edge.** As it scrolled, the last few pixels showed a sliver of the map's left side. The original shows 312 of the 320 pixels on that screen, so the last eight are now black, as they were on the original's screen.
- **Added: quicksave and quickload.** F6 keeps the level exactly as it is, and F9 goes back to it, from that level or a later one; on a pad, Select with R1 and L1. Only in plain play: not in a demo, while a life is being lost or on the summary. It's written to a file too, of some 25 KB, so F9 after starting the game again goes back to it, and so does Continue in the title's menu; the pause menu has Save and Load. A word on the page says what happened.

- **Fixed: the next level starts at once after the summary.** Its first page was held for as long as the summary and the map before it had been up, with the level's picture showing, nothing in it, and its music playing: a minute's reading meant a minute's wait.

### Cheats

- **Added: Finish the level.** As if its way out had been taken: on to the summary, or the next level.
- **Added: Show warps.** The places where ducking takes the caveman somewhere else are marked in blue with a V, beside the secrets' gold question marks.

- **Changed: cheats are in the pause menu unless turned off.** The `cheats` setting is on unless it says `off`, and `--cheats off` hides them for a run.
- **Changed: god mode has two levels.** No damage is what god mode was: blows land and knock the player back, and cost nothing. Untouchable is new: blows don't land at all, and the player blinks white where one would have. A boss's tree still pushes the player back from its far side.
- **Changed: a fall costs a life in god mode.** It gave the life back before. Infinite lives, new, covers it.
- **Added: Infinite lives.** A life lost isn't counted and the last one doesn't end the game, with or without god mode.
- **Added: Switch the lights.** The level's colours go dark or come back, as its own switches do it.
- **Changed: Spawn a bonus is Give, and shorter.** An extra life, a bomb, the club, the hammer, the hatchet and the battle axe. Food, the gem and the six letters are gone from it.

### Handhelds

- **Added: gamepads.** Any pad SDL knows: the d-pad or left stick moves, the bottom face button jumps and picks in menus, the left one attacks, the right one goes back, Start opens the menu, and Select with the top or left button opens the cheats or writes a bug report. Options, Controls, Gamepad picks a layout, Xbox or Nintendo, or gives a button to jump, attack, the menu or back by pressing it.

- **Added: `-f` or `--fullscreen` starts on the whole screen.** A handheld's launcher can pass it. Most handhelds give a program the whole panel whatever it asks for, so nothing changes there; one whose system runs a desktop would otherwise show the game in a small window.

## 0.2.0, 2026-11-09

The first numbered version. In Classic the game plays from its title to its end, held against the original program, and Enhanced draws its levels anew.

### Classic

- **Added: the whole game.** Every level with its enemies, hazards and bosses, the world map, warps and secret routes, game over, the castle, the end and the credits, at 320 by 200 in 16 colours and moving as the original does.
- **Added: the title as it was.** The intro, the title, Beginner or Expert, passwords with the original's own codes, and the attract demo.
- **Added: sound.** The game's own music and effects, as the original plays them or in high quality, with music and effects volume and stereo width.
- **Added: menus.** Esc opens a menu over the title or the game: start at any level, restart a level, options, key remapping, About, and quitting asked first.
- **Added: cheats, off by default.** God mode, refill, warp to a level, beat the boss, spawn a bonus and show secrets.
- **Added: bug reports.** F5 saves a screenshot, the game's state and the keys pressed, and the keys can be played back.
- **Added: finding the game.** A GOG install is found on macOS and Linux, or asked for once.
- **Added: the year screen, if asked for.** The original says it's still working in the year the clock gives; by default the clock is the game's own year, so the demo plays.

### Enhanced

- **Added: Enhanced, one switch in Options.** Levels are drawn from their parts, each upscaled once (xBRF, OmniScale, MMPX and the simpler scalers), with smooth motion between the game's steps, widescreen showing more of the level, and the menus and the status bar in an HD face.
- **Added: Enemies spawn: Wider.** An option that changes play: enemies come in by the whole wide picture. Off by default, and a recording keeps it.
- **Changed: every screen fills the window in Enhanced, keeping its shape.** The title, the map, the tally and the end had stayed at whole-pixel sizes with bars all round. Classic still grows by whole pixels.
- **Faster on handhelds.** On a Powkiddy A12 and a TrimUI Smart Pro, a level's picture costs less than half of what it did, and high-quality sound about a third less.
- **Changed: sound plays at the device's own rate** from 44.1 kHz up, so it isn't resampled on its way out.

### For testing

- `--version`, `--timedemo` and `--frame-stats` for benchmarks, `--record` and `--replay` for runs, and the list in `docs/DEBUG_HOOKS.md`.
