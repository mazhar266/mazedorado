# Benchmark

**On an NVIDIA GeForce RTX 3060 Laptop the game runs at 140 to 171 pictures per second** in 1920 × 1080, on Low, Medium and High. It was not measured on other graphics cards. If it is not smooth on yours, choose a lower quality; Medium is the default.

Three things are kept apart here: frame times of the present version, frame times of the first version, from **before** the village, the people and the effects were made anew, and counts that do not depend on the computer.

## Frame times of the present version

Measured by the author on 30 December 2026 with the command of the next part: NVIDIA GeForce RTX 3060 Laptop GPU, driver 32.0.16.2147, Windows on x86-64, Direct3D 12, 1920 × 1080, 900 pictures for each line, the first 60 not counted, without vertical synchronization. Times in milliseconds; 60 pictures per second need 16.67 or less.

| Place | Quality | Pictures per second | Mean | Median | p95 | p99 | Slowest passes on the graphics card |
|---|---|---:|---:|---:|---:|---:|---|
| Opening | Low | 171 | 5.8 | 5.8 | 6.7 | 7.4 | scene 0.9, depth 0.2, tone mapping 0.2, smooth edges 0.2, shadows of still things 0.2 |
| Opening | Medium | 165 | 6.1 | 6.0 | 6.8 | 7.4 | scene 0.8, temporal upscaling 0.3, depth 0.2, tone mapping 0.1, shadows of still things 0.1 |
| Opening | High | 150 | 6.7 | 6.6 | 7.7 | 8.3 | scene 1.8, motion blur 0.9, temporal upscaling 0.4, near shade 0.4, depth 0.4 |
| Market road | Low | 160 | 6.3 | 6.2 | 6.9 | 7.6 | scene 1.1, depth 0.3, tone mapping 0.2, smooth edges 0.2, shadows of still things 0.1 |
| Market road | Medium | 145 | 6.9 | 6.9 | 7.5 | 8.2 | scene 1.0, temporal upscaling 0.3, depth 0.2, tone mapping 0.1, trace reflections 0.1 |
| Market road | High | 140 | 7.1 | 7.0 | 8.1 | 8.6 | scene 2.3, motion blur 1.0, depth 0.4, temporal upscaling 0.4, near shade 0.4 |

- 99 of 100 pictures are ready in 8.6 ms or less, about half of the time that 60 pictures per second allow.
- High costs only about one millisecond more than Low, and the slowest passes of the graphics card are short. So on this computer most of the time is probably not spent on the graphics card but on the processor.
- Ultra and Cinematic were not measured. `--all` adds them.
- The two places are short parts of the game. The whole mission was not measured.

## Measure it on your computer

Build the release, close other programs, plug in a laptop, and run this in the root of the repository:

```sh
python3 samples/1971/source/benchmark.py
```

In an unpacked package, run the same file from the folder of the player: `python3 samples/1971/source/benchmark.py`, or `python3 game/source/benchmark.py` in the package with this game alone.

It plays two places without a window, the opening and the market road in the rain, on Low, Medium and High at 1920 × 1080, 900 pictures each, and writes `build/1971-benchmark/report.md` (in a package `1971-benchmark/report.md` beside the player): the graphics card, its driver and the system, and for each quality pictures per second, mean, median, slow pictures (p95, p99), the slowest passes on the graphics card and, for the opening, the times of the first version. `report.json` beside it has every detail. The report is written again after every line, so a stopped run keeps what it has. Without a graphics card it says so and measures nothing. `--all` adds Ultra and Cinematic, `--window 1280x720` another size. It needs Python 3.9 or newer. Before the first line it prepares compressed pictures, as a normal game does; this can take some minutes the first time and is not counted.

**Without Python**, measure the opening with the player itself. This too says something only on a computer with a graphics card; if the file has `"software": true`, the processor drew the pictures. Start the game, choose the quality under Settings, Graphics, and quit. Then run the line for that quality, in Windows with `maze_player` instead of `./maze_player`:

```sh
./maze_player samples/1971 --window 1920x1080 --frames 900 --input samples/1971/source/benchmark_opening.json --benchmark low.json
./maze_player samples/1971 --window 1920x1080 --frames 900 --input samples/1971/source/benchmark_opening.json --benchmark medium.json
./maze_player samples/1971 --window 1920x1080 --frames 900 --input samples/1971/source/benchmark_opening.json --benchmark high.json
```

The lines differ only in the name of the file; the quality is the one you chose. In the repository the player is `./build/release/bin/maze_player`. The first run after a change of quality also prepares pictures, so take the second one. It starts a new game: Continue then begins at the first chapter, and chapters that were open stay open.

## Frame times of the first version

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

## The present version against the first one

**Only a rough guide, not a frame rate.** Both versions ran on the same computer without a graphics card, where the processor draws (Mesa llvmpipe), with the same player, at 960 × 540, at the same three pictures of the recorded mission `tests/ferry.json`. The number is the time of the processor for one picture. Each value is the median of three rounds; a round of the present version is the mean of the last pictures before that point, those that draw the kept shadows again included. Measured on 30 December 2026, on a state that differs from the present one only in the clothes of two persons and a softer camera at the edge of the water. A graphics card has other strengths: the relation can be better or worse there.

| Quality | Place | First version, ms | Now, ms | Ratio | Three rounds now |
|---|---|---:|---:|---:|---|
| Low | School yard | 500 | 419 | 0.84 | 419, 412, 424 |
| Low | The first family walks home | 675 | 457 | 0.68 | 457, 460, 450 |
| Low | Market road | 491 | 448 | 0.91 | 443, 457, 448 |
| Medium | School yard | 615 | 757 | 1.23 | 730, 758, 757 |
| Medium | The first family walks home | 997 | 765 | 0.77 | 760, 782, 765 |
| Medium | Market road | 773 | 823 | 1.06 | 848, 823, 794 |
| High | School yard | 1287 | 1691 | 1.31 | 1670, 1691, 1696 |
| High | The first family walks home | 2355 | 1725 | 0.73 | 1718, 1725, 1726 |
| High | Market road | 1821 | 1684 | 0.92 | 1677, 1684, 1698 |

## What is drawn

Counts do not depend on the computer. They are of one picture at 960 × 540. Shadows count too; when the kept shadows are drawn again, a picture has more.

| Quality | Place | Draw calls, first / now | Triangles, first / now | Lights, first / now |
|---|---|---:|---:|---:|
| Low | School yard | 147 / 996 | 527,491 / 503,427 | 7 / 18 |
| Low | The first family walks home | 171 / 641 | 476,184 / 241,864 | 5 / 15 |
| Low | Market road | 151 / 780 | 409,130 / 372,026 | 6 / 16 |
| Medium | School yard | 154 / 729 | 642,951 / 462,709 | 7 / 18 |
| Medium | The first family walks home | 178 / 692 | 592,439 / 321,612 | 5 / 15 |
| Medium | Market road | 159 / 836 | 537,790 / 459,428 | 6 / 16 |
| High | School yard | 190 / 878 | 769,976 / 878,965 | 7 / 18 |
| High | The first family walks home | 203 / 857 | 723,578 / 664,396 | 5 / 15 |
| High | Market road | 180 / 1,006 | 688,622 / 825,517 | 6 / 16 |

The heaviest view found is the film of the departure, on Medium 1,192 draw calls, 1,432,270 triangles and 24 lights.

## Memory

Memory of the whole process in MB, measured on 30 December 2026 on the same computer without a graphics card: 1,500 steps of each version's own recorded mission, every 30th drawn, at 960 × 540, with the picture cache already filled. Medium and High are measured twice, both runs within 10 MB of each other; Low once.

| Quality | First version: at the end / highest | Now: at the end / highest | Of these, what a graphics card would hold now |
|---|---:|---:|---:|
| Low | 667 / 673 | 1,168 / 1,174 | 345 |
| Medium | 665 / 688 | 1,282 / 1,288 | 375 |
| High | 742 / 748 | 1,905 / 1,908 | 726 to 756 |

The game itself holds about 363 MB on Medium, the first version about 250. That stayed the same over 20,000 steps of the mission. The rest belongs to the software driver, which also keeps the part of the graphics card in the main memory. With a graphics card and its own driver the number should be smaller; how much is not measured. A laptop whose graphics share the main memory needs the part of the graphics card there as well.

High needs more than it would have to, because the game starts with the smaller pictures of Medium, the default, and loads them again in full size.

## What costs what on Medium

Measured in the same way in the school yard, one run for each line, on an earlier state of the same work: shadows were not yet kept, and some effects have become cheaper since. So take the order from it, not the numbers. The whole picture took 1106 ms then.

| Without | Saves, ms |
|---|---:|
| all trees | 205 |
| occlusion in corners (`ambient_occlusion`) | 140 |
| plants beyond half the distance (`detail_distance` 0.5) | 130 |
| shadows of trees | 125 |
| temporal upscaling and smoothing | 105 |
| a picture scale of 0.6 | 95 |
| grass | 80 |
| water | 75 |
| fog in the air | 75 |
| other plants | 70 |
| reflections | 45 |
| shadows beyond 20 metres | 45 |
| the ground | 15 |
| depth of field | 10 |
| rain, shadows of small things | not measurable |

If the game is not smooth, lower the quality by one step first; each step sets all of these together.
