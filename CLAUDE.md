# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

Mazedorado is a 2D game engine in C++17 using SDL2, Lua (through sol2), GLM and Dear ImGui.

## Commands

Dependencies on Ubuntu (the Makefile targets Linux; Windows libraries are zipped in `win64_redist/`):

```bash
sudo apt install build-essential libsdl2-dev libsdl2-image-dev libsdl2-ttf-dev libsdl2-mixer-dev liblua5.4-dev
```

```bash
make         # compiles everything in one g++ call (no incremental build) into ./gameengine
make run     # run from the repository root: asset paths are relative to it
make clean
```

There are no tests and no linter. To smoke test without a display, run headless and look for `ERR:` lines:

```bash
SDL_VIDEODRIVER=dummy SDL_AUDIODRIVER=dummy timeout 5 ./gameengine 2>&1 | grep -a "ERR:"
```

- `-Wsign-compare` warnings from `ECS.h` and `ECS.cpp` are existing noise.
- `./gameengine` is not in `.gitignore`; do not commit it.
- `SRC_FILES` in the Makefile lists directories one by one, so a `.cpp` file in a new directory must be added there. Systems, components and events are header only.

In the game: arrow keys move, space shoots, F1 toggles debug mode (colliders and the ImGui enemy spawner), Escape quits.

## Architecture

`Game` (`src/Game/Game.cpp`) owns the `Registry`, `AssetStore`, `EventBus` and Lua state. `Setup()` registers the systems, creates the Lua bindings and loads a level; the level number is hard coded there. `Run()` then loops over `ProcessInput`, `Update` and `Render`. The frame rate is not capped (`FPS` in `Game.h` is unused); movement uses delta time.

### ECS (`src/ECS/`)

- `Entity` is an id plus a `Registry*`. Components live in a packed `Pool<T>` per type; each entity has a `Signature` bitset (at most 32 component types).
- A system calls `RequireComponent<T>()` in its constructor and iterates `GetSystemEntities()`. There is no virtual `Update`: each system has its own signature, and `Game` calls it explicitly in `Update()` or `Render()`.
- Creating and killing entities is deferred to `Registry::Update()`, once per frame. Entities are matched to systems only at that point, so adding or removing a component later does **not** change which systems see the entity.
- `GetComponent` returns a reference into a vector that may be resized: adding a component of the same type can invalidate it. Use `auto&` to modify a component; plain `auto` copies it.
- Components need a constructor with defaults for all arguments, because pools are pre-sized.

### Events (`src/EventBus/`)

Events are dispatched synchronously. All subscriptions are cleared and made again every frame in `Game::Update()`, so a system that listens to events needs its `SubscribeToEvents` call there. Key events are emitted in `ProcessInput()`, before that reset, and reach the previous frame's subscribers.

### Game rules in C++

Behaviour depends on hard coded names: the tag `player` and the groups `enemies`, `projectiles` and `obstacles` (see `DamageSystem`, `MovementSystem`, `ProjectileEmitSystem`). Projectiles always use the asset id `bullet-texture`, so a level with emitters must define it.

### Levels (`assets/scripts/LevelN.lua`)

Each script defines a global `Level` table with `assets`, `tilemap` and `entities`, which `LevelLoader.cpp` turns into entities and components.

- Lists **start at index 0** (`[0] =` on the first item) and loading stops at the first missing index. Without `[0]`, nothing loads.
- Lua component keys do not always match the C++ names, for example `keyboard_controller` and `on_update_script`. A new component needs a block in `LevelLoader.cpp` to be usable from Lua.
- Emitter `repeat_frequency` and `projectile_duration` are whole seconds in Lua and milliseconds in C++.
- `.map` files hold two digits per tile, row then column in the tileset, with one separator character. Every tile becomes an entity.
- `on_update_script = { [0] = function(entity, delta_time, ellapsed_time) ... end }` runs every frame. The functions Lua can call are bound in `ScriptSystem::CreateLuaBindings`.

### Bundled libraries (`libs/`)

GLM, ImGui, sol2 and the Lua headers are vendored. The Lua headers are 5.4 and must match the linked version (`-llua5.4`).

## Roadmap

`docs/plan.md` describes Mazedorado 2 (a general purpose 2D engine, to live in a separate `mazedorado2` repository) and Mazedorado 3 (3D). This repository is version 1.
