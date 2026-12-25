# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

Mazedorado 2 is a general purpose 2D game engine in C++20. A game is a folder of JSON and Lua with **no C++**; the generic `maze_player` runs it and `maze_editor` edits it. Version 1 (SDL2, Makefile) is separate code in the history before this version.

## Commands

System packages for Linux are listed in `README.md`. CMake downloads the pinned libraries on the first configuration.

```bash
cmake --preset debug            # or: release. Output goes to build/<preset>/
cmake --build --preset debug
./build/debug/bin/maze_player samples/tank
./build/debug/bin/maze_editor samples/tank
```

```bash
ctest --preset debug -j3                 # everything, several minutes because of the replays
ctest --preset debug -LE "smoke|replay"  # unit tests only
ctest --preset debug -R physics2d        # one module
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

New `.cpp` files in `engine/<module>/src`, `editor/src` and `tests/<module>` are globbed; do not edit CMake for them.

## Architecture

The contracts are in the docs. Read the relevant one before changing behaviour, and update it in the same change:

- `docs/architecture.md`: modules, frame order, entity lifetime, threads, file formats, player options
- `docs/lua-api.md`: everything scripts can call, and the callbacks
- `docs/components.md`: JSON fields, defaults and units of every component
- `docs/plan.md`: roadmap, decisions, and what is deliberately left for later

Rules that span the code base:

- **No game rules in the engine.** If a sample needs a C++ change only it would use, the design is wrong. Health, damage and enemies belong in Lua.
- **Dependency direction** follows the module table in `docs/architecture.md`. `core`, `platform`, `ecs`, `assets` and `scene` must not assume 2D, because version 3 will reuse them.
- **Third-party headers stay out of public headers** (`engine/<module>/include`), except nlohmann/json. SDL, Box2D, Lua and sol2 are private to their modules.
- **Components are described once**, in `register_*_components`. Scene files, the editor's inspector and Lua's `entity:get/set/add` all come from that description.
- **Destroy entities with `Registry::queue_destroy` during a step**, never `destroy`. Component references are invalid after adding or removing a component of that type, so do not hold them across calls into Lua.
- **Only the main thread** touches the registry, Lua, the renderer and audio. Asset loaders decode on worker threads and return a function that finishes on the main thread.
- Functions that can fail return `Result<T>`; library exceptions are caught inside the module.
- Scenes and scripts name assets by ID from the manifest (`assets.json`), never by path. Unknown keys in data files are errors.

The sensor and overlap logic in `physics2d` replaces Box2D's own sensors on purpose: those miss tile chains and fast bodies.

## Tests

`samples/` doubles as the integration test. `samples/<game>/smoke.json` and `samples/<game>/tests/*.json` are recorded input played with `--fixed`; `tests/smoke/replays.json` lists their length and the log text that proves the outcome. A change to physics, frame order or a sample's scripts can shift a replay: find out why before recording a new one.
