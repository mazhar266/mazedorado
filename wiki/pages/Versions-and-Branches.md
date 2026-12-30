| Version | What it is | Branch |
|---|---|---|
| 3 | 2D and 3D engine in C++20. Extends version 2 | `main` |
| 2 | 2D engine in C++20 | [`v2`](https://github.com/mazhar266/mazedorado/tree/v2) |
| 1 | The first 2D engine, in C++17 with SDL2 | [`v1`](https://github.com/mazhar266/mazedorado/tree/v1) |

The branch `v3` holds the state in which version 3 was merged into `main`. New work goes to `main`.

## Which one should I use?

Version 3, also for 2D games. Every project of version 2 runs in it unchanged and stays 2D: scenes, prefabs, scripts and saved games. Tests check that on every change.

Version 1 is separate code. Its games were partly written in C++ and do not run in the newer versions. The tank game shows how one was [rebuilt](Sample-Details#the-tank-game-and-version-1).

## Finished and test versions

- The page [Releases](https://github.com/mazhar266/mazedorado/releases) has packages of finished versions, and of test versions, which are marked "Pre-release".
- The page [Actions](https://github.com/mazhar266/mazedorado/actions) has test packages of single states of the code.

The [roadmap](Roadmap) says what each version contains, what is proven, and what comes next.

## File versions

Project files have a number of their own that has nothing to do with the version of the engine. A file is `"version": 1` until it uses something that came with 3D, and then `"version": 2`. The editor takes care of that. [Project files](Project-Files) has the formats.
