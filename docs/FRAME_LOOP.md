# The frame loop

One frame is `systems::run_frame`, the program's loop at `cs:0214` as a list of phases. Each is a function, and new work goes in a phase or in the list, not in the driver's body. **This order is a contract.** Each phase reads what the last one left, and the random numbers come in this order, so moving one changes the game. `scripts/check_frame_loop.py` fails if this list and the code part.

1. `age_trail_markers`: the trail behind the player ages.
2. `weapon_hits`: the weapon and thrown weapons against blocks and enemies, from last frame's places.
3. `run_enemies`: a boss, a level's own enemy, each enemy, then any new ones from their records.
4. `run_thrown`: thrown weapons move.
5. `run_pickups`: pickups fall and bounce.
6. `run_effects`: score and effect sprites.
7. `move_platforms`: platforms, carrying the player.
8. `player_phase`: F1, F2 and pause, then the keys, the move state, speed, and the map.
9. `player_contact`: the player against enemies and pickups.
10. `list_bonuses`: what's on the screen to take.
11. `check_warps`: through a warp, with its wipe and its far end's phases.
12. `check_rising_walls`: walls set off, and rising.
13. `follow_player`: the camera.
14. `draw_view`: tiles, the view to the back page, sprites, and front tiles over them.
15. `run_sparkles`: each one a pixel on the back page.
16. `run_wind`: the wind's particles, on the same page.
17. `check_level_end`: a way out, a death, or the demo's end, which leave the loop.
18. `end_of_frame`: status bar, flip, timer, colours, bonus sets, shake.

Three things leave by what `run_frame` returns, and `app::LevelRun` and `app::Session` take them from there: a lost life, a level's end, and the game's. A window's only say is the keys between frames, and showing what's on the card from within a frame, through `State::show_page`, which changes nothing.
