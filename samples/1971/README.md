# 1971 — শেষ নৌকা / The Last Ferry

A single-player, third-person Mazedorado sample set in a fictional Bengali village in August 1971. Take the role of Rafiq, a Mukti Bahini fighter helping a teacher reunite three households. This is one complete mission. Allow roughly 10–15 minutes. It contains wartime displacement and non-graphic combat.

## Run

From the repository root, use the [engine build prerequisites](../../README.md) and run

```sh
cmake --preset release
cmake --build --preset release --target maze_player maze_editor -j3
./build/release/bin/maze_player samples/1971
```

Open the editable scene with `./build/release/bin/maze_editor samples/1971`. The shipped assets work offline. No Python, network connection or Sound account is needed to play.

## Controls

Bangla is the default. Press **L** in a menu for English. Speech stays in Bangla. Use W/S or the D-pad to select a row, left/right to adjust settings and Enter or the south button to confirm. Menus also accept clicks.

| Action | Keyboard and mouse | Controller |
|---|---|---|
| Move and look | WASD and mouse or arrows | Left and right sticks |
| Follow the route | Hold F and W | Hold right stick button and push left stick forward |
| Interact | E | North |
| Sprint, jump or vault | Hold Shift, Space | Left stick button, south |
| Crouch at cover, go prone | C, Z | East, D-pad down |
| Aim, fire | Right, left mouse buttons | Left, right triggers |
| Reload, switch weapon | R, Q | West, right bumper |
| Switch shoulder | V | Left bumper |
| Map, pause | Hold Tab, Esc | Back, Start |
| Skip a scene | Enter | Start |

**Focus** turns toward a nearby visible patrol and stops guided movement. Hold fire to drive the patrol back, or release focus to move and aim freely. Reloading starts automatically on empty with reserves. Let the families catch up before taking attendance. Water outside the jetty and in the pond triggers swimming. Look for an optional letter west of the school.

Settings include difficulty, camera shake, sensitivity, subtitle size, three audio levels and five graphics presets. Low leaves out volumetric fog, reflections and depth of field and draws plants less far; Medium, the default, has all of them in a simple form and draws the 3D picture at 0.62 of the width and height; High, Ultra and Cinematic raise resolution, shadows and distances. On an NVIDIA RTX 3060 Laptop it runs at 140 to 171 pictures per second on Low, Medium and High, see [the benchmark](BENCHMARK.md). In Controls, swap adjacent action bindings with left/right. Edit [project.json](project.json) for arbitrary physical key assignments. F3 toggles route and AI diagnostics.

## Verification and packaging

```sh
ctest --preset release -R '1971' -j2 --output-on-failure
python3 samples/1971/source/check.py
```

CTest runs the player, editor and three fixed-step replays with isolated saves. The optional offline check uses ffprobe. `python3 samples/1971/source/benchmark.py` measures the frame times on your computer, see [the benchmark](BENCHMARK.md). The normal player stores settings and the latest checkpoint in the Mazedorado preference directory under `mazedorado/liberation-1971/saves`. Selecting a chapter changes Continue and preserves unlocked chapters. New game restarts the mission and clears the optional letter.

For a Linux folder and zip, run `python3 samples/1971/source/package.py` after the release build. Extract the archive and launch `maze_player` beside `game/`. For other platforms, follow the [native packaging guide](../../docs/guide.md#publishing) with the matching player, licenses and platform libraries. This game has the [GPL v3](LICENSE), other than the engine: who passes it on, also changed, has to offer its source too.

## Known limits

- The speed was measured on one computer only, with an NVIDIA RTX 3060 Laptop and Direct3D 12, and not on Ultra and Cinematic. Graphics cards of AMD, Intel and Apple were not tried with this version.
- Bare feet look too orange under water.
- When the player comes out of the water, he stands up for about a third of a second with his legs wide apart.
- The families follow fixed ways. Only the guided walk of the player goes around obstacles by itself.
- On Low, Medium and High the shadows of plants do not move in the wind. They are drawn again when the camera has moved one or two metres. Ultra and Cinematic draw them in every picture.
- On High, Ultra and Cinematic the game loads its pictures twice at the start, first in the size for Medium. That takes longer and needs more memory.
- The voices are synthetic. Native speakers have not reviewed them yet.

## Project notes

- [Design and mission structure](DESIGN.md)
- [Technical architecture and regeneration](ARCHITECTURE.md)
- [Historical sources and fictional elements](HISTORICAL_REFERENCES.md)
- [Credits](CREDITS.md) and [asset register](ASSET_LICENSES.md)
- [Benchmark](BENCHMARK.md) and [roadmap](ROADMAP.md)
