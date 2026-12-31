# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

Mazedorado 3 is a general purpose 2D and 3D game engine in C++20. It extends version 2: every version 2 project runs unchanged. A game is a folder of JSON and Lua with **no C++**; the generic `maze_player` runs it and `maze_editor` edits it. Version 1 (SDL2, Makefile) is separate code on the branch `v1`; version 2 is on `v2`, and version 3 is developed on `main`.

## Commands

System packages for Linux are listed in `README.md`. CMake downloads the pinned libraries on the first configuration. `release-2d` is a preset without the 3D modules (`MAZE_ENABLE_3D=OFF`); 2D must build and pass its tests there too.

```bash
cmake --preset debug            # or: release. Output goes to build/<preset>/
cmake --build --preset debug
./build/debug/bin/maze_player samples/tank
./build/debug/bin/maze_editor samples/warm-by-nightfall   # the 3D sample
```

```bash
ctest --preset debug -j3                 # everything, several minutes because of the replays
ctest --preset debug -LE "smoke|replay"  # unit tests only
ctest --preset debug -R physics2d        # one module
ctest --preset compat                    # version 2 projects work as before (labels compat, smoke, replay)
MAZE_GPU_TESTS=require ctest --preset debug -L gpu   # tests that draw in 3D; without a device they fail, not skip
./build/debug/tests/maze_test_script -tc="*reload*"   # single doctest cases (set SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy)
ctest --preset debug -R replay_rpg_quest # one recorded playthrough
```

```bash
cmake -DMODE=fix -P cmake/Format.cmake   # clang-format 18; CI fails without it
```

Run a game without a display, the way the tests do:

```bash
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy ./build/debug/bin/maze_player samples/tank --hidden --fixed --strict --frames 300 --screenshot out.png
```

3D works the same way. Without a graphics card it needs Mesa's software driver (`mesa-vulkan-drivers`) and is slow: `--draw-every 0` runs the game without drawing, `--draw-every 0 --screenshot` draws only the last frame. `MAZE_GPU_VALIDATION=1` checks every call to the graphics card (`vulkan-validationlayers`).

```bash
cpack --config build/release/CPackConfig.cmake   # the package; launchers and START-HERE.txt come from packaging/
```

New `.cpp` files in `engine/<module>/src`, `editor/src` and `tests/<module>` are globbed; do not edit CMake for them.

## Architecture

The contracts are in the docs. Read the relevant one before changing behaviour, and update it in the same change:

- `docs/architecture.md`: modules, frame order, entity lifetime, threads, file formats, player options
- `docs/lua-api.md`: everything scripts can call, and the callbacks
- `docs/components.md`: JSON fields, defaults and units of every component
- `docs/plan.md`: roadmap, decisions, and what is deliberately left for later
- `docs/platforms/`: plans for Android, iOS, Xbox, PlayStation 5 and Switch 2. Public sources only: nothing that is under a non-disclosure agreement may enter this repository

The wiki on GitHub is made from `docs/` and `wiki/` by `wiki/build.py`. After changing headings or links, run `python3 wiki/build.py --check`.

Rules that span the code base:

- **No game rules in the engine.** If a sample needs a C++ change only it would use, the design is wrong. Health, damage and enemies belong in Lua.
- **Dependency direction** follows the module table in `docs/architecture.md`. `core`, `platform`, `ecs`, `assets` and `scene` serve 2D and 3D and must assume neither.
- **Third-party headers stay out of public headers** (`engine/<module>/include`), except nlohmann/json. SDL, Box2D, Lua, sol2, NRI and Jolt are private to their modules.
- **Components are described once**, in `register_*_components`. Scene files, the editor's inspector and Lua's `entity:get/set/add` all come from that description.
- **3D modules**: `gpu` (the only one that sees NRI and a graphics API), `model` (glTF), `physics3d` (Jolt), `animation3d`, `render3d`. `runtime` knows them only through `runtime/systems3d.hpp`, and `src/systems3d.cpp` connects them.
- **Two renderers, one interface.** 2D projects draw with `SDL_Renderer`. A project with `"dimension": "3d"` draws everything, also 2D elements, with the second implementation of `Renderer2D` in `render3d`.
- **3D coordinates**: right-handed, y up, forward is -z, metres, degrees. Angles `[x, y, z]` mean `Ry * Rx * Rz`. Quaternions inside the engine, depth reversed (1 near, 0 far).
- **Optional features of graphics cards** (mesh shaders, ray tracing, indirect count, timing) are detected and need a way without them: macOS and software drivers do not have them. Shaders are Slang, compiled during the build.
- **Destroy entities with `Registry::queue_destroy` during a step**, never `destroy`. Component references are invalid after adding or removing a component of that type, so do not hold them across calls into Lua.
- **Only the main thread** touches the registry, Lua, the renderer and audio. Asset loaders decode on worker threads and return a function that finishes on the main thread.
- Functions that can fail return `Result<T>`; library exceptions are caught inside the module.
- Scenes and scripts name assets by ID from the manifest (`assets.json`), never by path. Unknown keys in data files are errors.

The sensor and overlap logic in `physics2d` replaces Box2D's own sensors on purpose: those miss tile chains and fast bodies.

## Tests

`samples/` doubles as the integration test. `samples/<game>/smoke.json` and `samples/<game>/tests/*.json` are recorded input played with `--fixed`; `tests/smoke/replays.json` lists their length and the log text that proves the outcome. A change to physics, frame order or a sample's scripts can shift a replay: find out why before recording a new one.

## Never change

- **The promise to version 2.** Its projects, scenes, prefabs, scripts and saved games behave exactly as before. Never change, skip, weaken or record again a version 2 test, picture or replay (`tests/compat`, the 2D games in `samples/`) to get a change through: a shifted replay is a bug in the change.
- **File versions.** Files of version 1 stay valid and are saved as version 1 while they use nothing new. New components and fields are marked `.since(2)` or `{.since = 2}` and are never written into version 1 files.
- **Equal results on all systems.** Our code is compiled with `-ffp-contract=off`, so that recorded games give the same result on x86-64 and ARM64.
- **Validation messages of the graphics card fail the tests.** Correct the cause; do not filter them.
- **Licences.** The engine has the MIT licence, so that closed games can be sold; no GPL or LGPL library may be linked. `samples/1971`, `samples/skyhop` and the pictures and maps of `samples/tank` have the GPL 3; never copy from them into MIT parts. Libraries are pinned with a SHA256, linked statically and have a free licence (MIT, BSD, zlib, Apache 2.0 or similar); no SDK whose terms a user has to accept. Art is original or CC0, with its source in the game's `CREDITS.md`.
