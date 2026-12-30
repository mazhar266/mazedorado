# Benchmark

Two things are kept apart here: frame times on a real graphics card, which are **from before** the village, the people and the effects were made anew, and counts of the present version, which do not depend on the computer.

**Not measured yet: the frame rate of the present version on any graphics card.** It was made on a computer without one. Nothing below says how fast it is now. Until somebody measures it, start with Medium; if it is not smooth, choose Low. One command measures it, see the next part.

## Measure it on your computer

Build the release, close other programs, plug in a laptop, and run this in the root of the repository:

```sh
python3 samples/1971/source/benchmark.py
```

In an unpacked package, run the same file from the folder of the player: `python3 samples/1971/source/benchmark.py`, or `python3 game/source/benchmark.py` in the package with this game alone.

It plays two places without a window, the opening and the market road in the rain, on Low, Medium and High at 1920 × 1080, 900 pictures each, and writes `build/1971-benchmark/report.md` (in a package `1971-benchmark/report.md` beside the player): the graphics card, its driver and the system, and for each quality pictures per second, mean, median, slow pictures (p95, p99), the slowest passes on the graphics card and, for the opening, the times of the first version. `report.json` beside it has every detail. The report is written again after every line, so a stopped run keeps what it has. Without a graphics card it says so and measures nothing. `--all` adds Ultra and Cinematic, `--window 1280x720` another size. It needs Python 3.9 or newer. Before the first line it prepares compressed pictures, as a normal game does; this can take some minutes the first time and is not counted.

**Without Python**, measure the opening with the player itself. Start the game, choose the quality under Settings, Graphics, and quit. Then run the line for that quality, in Windows with `maze_player` instead of `./maze_player`:

```sh
./maze_player samples/1971 --window 1920x1080 --frames 900 --input samples/1971/source/benchmark_opening.json --benchmark low.json
./maze_player samples/1971 --window 1920x1080 --frames 900 --input samples/1971/source/benchmark_opening.json --benchmark medium.json
./maze_player samples/1971 --window 1920x1080 --frames 900 --input samples/1971/source/benchmark_opening.json --benchmark high.json
```

The lines differ only in the name of the file; the quality is the one you chose. In the repository the player is `./build/release/bin/maze_player`. The first run after a change of quality also prepares pictures, so take the second one. It starts a new game: Continue then begins at the first chapter, and chapters that were open stay open.

## Frame times before the change

All numbers of this part belong to the first version of the sample. Medium has a smaller 3D scale now (0.62 with temporal upscaling instead of 0.80), High 0.8 instead of 1.

Measured on Linux x86-64 with an AMD Ryzen 7 7730U, its integrated AMD Radeon Graphics adapter (RADV RENOIR), Vulkan and the Mazedorado 3.0.0 release player. There was no browser. The output window was 1920 × 1080. The game uses a fixed internal 3D scale for each preset. Menus and text render at output resolution.

Each run played [smoke.json](smoke.json) once with a fresh preference folder, dummy SDL video and audio devices, fixed input, no vertical synchronization and real GPU drawing on every frame. The first 60 of 900 frames warmed up the engine. The remaining 840 cover the path to the school, the first interaction, weather and dialogue. This is a repeatable opening segment. The full evacuation replay checks game state with rendering disabled and supplies no FPS data.

| Preset | 3D scale | Average FPS | Mean ms | Median ms | p95 ms | p99 ms | Max ms |
|---|---:|---:|---:|---:|---:|---:|---:|
| Low | 0.63 | 151.76 | 6.59 | 6.25 | 9.07 | 11.11 | 24.30 |
| Medium | 0.80 | 78.34 | 12.76 | 12.72 | 14.23 | 15.10 | 17.44 |
| High | 1.00 | 49.77 | 20.09 | 20.24 | 22.20 | 22.93 | 25.56 |
| Ultra | 1.00 | 38.27 | 26.13 | 26.38 | 28.86 | 29.95 | 31.72 |
| Cinematic | 1.25 | 25.90 | 38.61 | 38.84 | 41.08 | 45.58 | 112.58 |

**Medium is the default.** In the first version it stayed under the 16.67 ms target through the 99th percentile in this segment. Full internal 1080p on High fell short of 60 FPS. Lower quality first if frame pacing suffers. Hardware, display, thermal load and scene complexity can change these results. No Windows, macOS or physical controller measurements were made.

<!-- counts -->
