# Samples

Nine games, five in 2D and four in 3D. Each is a folder of data and Lua scripts and runs with the same `maze_player`:

```
maze_player samples/platformer
```

In a package, `maze_player` is beside the folder `samples`: write `./maze_player`, on Windows `.\maze_player.exe`. If you built it from source, it is `./build/release/bin/maze_player`. `maze_editor` opens the same folders. To learn how such a game is made, start with the [2D tutorial](../docs/tutorial.md) or the [3D tutorial](../docs/tutorial-3d.md).

| Folder | Game | Shows |
|---|---|---|
| [`tank`](tank) | The tank game of Mazedorado 1, rebuilt. Fly to the landing base of level 1, then drive to the one of level 2 | Prefabs with changed values, shared script module, timers, health bars, day and night map |
| [`shooter`](shooter) | *Arena*: survive as many waves as you can | Mouse and twin stick aiming, waves, pickups, screen shake, high score, pause |
| [`platformer`](platformer) | *Coin Runner*: two levels with moving platforms, slimes and spikes | Tiled maps, jump with coyote time and jump buffer, checkpoints, scrolling background |
| [`rpg`](rpg) | *The Sun Stone*: a short quest in two maps | Dialogue with choices, bag, quest, doors, save and load |
| [`beat-them-up`](beat-them-up) | *Fossil Street*: one level against a gang that sells dinosaurs. The dinosaurs bite everybody | Close combat with height and depth, chained blows, enemies that take turns, fights that lock the camera, a boss |
| [`skyhop`](skyhop) | *Skyhop*, a 3D platformer. Follow 24 sun coins across the floating gardens of Sunbell Ridge and ring the bell | Double jumps, moving islands, beetle bounces, a checkpoint and a landing shadow |
| [`1971`](1971) | *1971 — The Last Ferry*. Help three households reach a boat in a fictional Bengali village during the Liberation War | Third-person action, skeletal animation, Bangla dialogue, a civilian escort and seven checkpoints |
| [`warm-by-nightfall`](warm-by-nightfall) | *Warm by Nightfall*, a 3D game: Fenn, the smallest stove, carries the fire through a snowed-in mountain village before night comes | Third person camera, carrying things, moving platforms, a puzzle with mirrors, machines that calm down, light and sky that change with the story, sounds with a place, graphics settings in the menu |
| [`kadamati`](kadamati) | *Kadamati Rally*, a 3D game: against the clock through tea hills, a ford, forest mud and rice fields, with a car of the best run to chase | Driving with a physics of its own in Lua, a road and land made by scripts, many thousands of plants, calls of a co-driver, tyre tracks, dust and water, an engine sound that follows the revs, three times of the day, saved best run |

## Controls

All games also work with a gamepad. Alt+Enter or F11 switches to full screen and back.

| Game | Keyboard and mouse |
|---|---|
| Tank | Arrow keys: turn and move (it keeps moving). Space: shoot. F1: show colliders. Enter: continue. Escape: quit |
| Arena | WASD: move. Mouse and left button, or arrow keys: aim and shoot. Enter: pause. Escape: title |
| Coin Runner | Arrow keys or A, D: run. Space, W or up: jump, hold for a higher jump. P: pause. Escape: title |
| The Sun Stone | Arrow keys or WASD: walk. Space or Enter: talk and choose. X: swing the sword. I: bag. Escape: menu with save and load |
| Fossil Street | Arrow keys or WASD: walk. J or X: hit; four hits in a row knock down. K or Space: jump, and J in the air: kick. L or C: throw the enemy in front of you at the others. Enter: pause. Escape: pause, then title |
| Skyhop | Move with WASD or arrows. Press Space to jump and again in the air for a second jump. Land on beetles to bounce. M toggles sound. Escape opens the pause menu. Use arrows and Enter or click a button. |
| 1971 | L changes menu language. Use WASD to move, mouse to look, E to interact, F to focus, Shift to sprint and Tab for the map. Right click aims and left click fires. [All controls](1971/README.md) |
| Kadamati Rally | WASD or arrow keys: throttle, brake, steer. Space: handbrake. R: back on the road. C: camera. L: headlights. Escape or P: pause |
| Warm by Nightfall | WASD or arrow keys: walk. Mouse: look. Space: jump, hold for a higher jump. E or right button: take, put down, use. F or left button: warm breath. Escape or P: pause |

## The tank game and version 1

The positions, pictures, speeds, damage and shooting intervals come from the level files of version 1. What is different:

- There is a title, a goal and an end. In version 1 you could fly around until you were shot down.
- The landing base in the middle of level 2 repairs the tank.
- Version 1 had a rule that enemies turn around at obstacles, but no level used it. Now sand bags are obstacles, and each level has a truck on patrol.
- The soldiers of level 2 can be hit. They had health in version 1, but shots went through them.
- Health bars and colliders use the size of the picture, also for planes that are turned.
- The debug window that added enemies is gone; use the editor.

## Tests

Input replays play the games without a person. They are in the repository; packages leave out most of them. `smoke.json` in each game plays the first 900 frames, starting at the title. The `tests` folders have longer ones:

| Replay | Frames | Start scene | What happens | Look for in the log |
|---|---|---|---|---|
| `tank/tests/level1.json` | 1900 | title | flies to the landing base | `landed in scenes/level1` |
| `tank/tests/level2.json` | 6500 | `scenes/level2` | drives to the last base, back to the title | `landed in scenes/level2` |
| `tank/tests/gameover.json` | 900 | title | is shot down, tries again | `player destroyed` |
| `shooter/tests/waves.json` | 1600 | title | clears two waves | `wave 2 cleared` |
| `shooter/tests/gameover.json` | 1400 | title | pauses, is defeated, plays again | `game over` |
| `platformer/tests/win.json` | 2300 | title | finishes both levels | `game won` |
| `rpg/tests/quest.json` | 4600 | `scenes/village` | saves, loads, finishes the quest | `quest done` |
| `rpg/tests/faint.json` | 900 | `scenes/cave` | is hurt, drinks a potion, faints | `player fainted` |
| `beat-them-up/tests/win.json` | 10374 | title | wins all five fights | `stage clear` |
| `beat-them-up/tests/continue.json` | 4182 | title | is defeated and goes on | `continued` |
| `skyhop/tests/win.json` | 960 | `scenes/ridge` | collects every sun and rings the bell | `bell rung with 24 coins` |
| `skyhop/tests/retry.json` | 1240 | `scenes/ridge` | returns to the flag, loses all hearts, restarts and bounces on a beetle | `beetle bounce` |
| `1971/tests/ferry.json` | 38900 | title | follows the register from the school to the ferry | `all aboard` |
| `1971/tests/retry.json` | 3500 | title | changes difficulty, falls and reloads | `resumed chapter 2` |
| `1971/tests/letter.json` | 1350 | title | reads the optional letter | `letter recovered` |
| `warm-by-nightfall/tests/win.json` | 14430 | title | lights all fires and the great furnace | `the evening is over` |
| `warm-by-nightfall/tests/continue.json` | 2150 | title | falls until the fire is out, goes on, leaves and comes back | `continued` |
| `kadamati/tests/run.json` | 6000 | title | drives the whole stage and sets a best time | `finish after` |
| `kadamati/tests/lost.json` | 13700 | title | drives backwards, into trees and away from the road, and still arrives | `finish after` |

```
maze_player samples/rpg --scene scenes/village --fixed --hidden --strict --input samples/rpg/tests/quest.json --frames 4600
```

A replay depends on the exact positions in the game. After a change to a level or to speeds, the replay may have to be recorded again.

## Origin of the files

- Pictures, helicopter sound and maps in `tank`: from the course with which version 1 started. They have the GPL v3, so do not use them in a closed game; see [CREDITS.md](tank/CREDITS.md). The pictures, sounds and maps of `shooter`, `platformer` and `rpg` were made for these samples and have the licence of this repository.
- Pictures and sounds in `beat-them-up`: public domain (CC0) from OpenGameArt.org, listed in [CREDITS.md](beat-them-up/CREDITS.md).
- `skyhop` has the [GPL v3](skyhop/LICENSE), with original 3D models, a painted sky, synthesized effects, CC0 birdsong and the Lilita One font. See [CREDITS.md](skyhop/CREDITS.md).
- `1971` has the [GPL v3](1971/LICENSE), with procedurally built models, original sound and art, CC0 surfaces and birdsong, and Noto fonts. See [CREDITS.md](1971/CREDITS.md).
- Everything in `warm-by-nightfall`: public domain (CC0). The models, pictures and some sounds are made by the scripts in its `source` folder; the authors of the music, the other sounds and the fonts are in [CREDITS.md](warm-by-nightfall/CREDITS.md).
- `kadamati`: built on the author's own Godot project, with models, land and pictures made by the scripts in its `source` folder, and CC0 music and sounds. All of it is listed in [CREDITS.md](kadamati/CREDITS.md).
- Fonts of the other games: *Press Start 2P*, *Silkscreen* and *VT323*, SIL Open Font License 1.1. The licence is next to each font file.
