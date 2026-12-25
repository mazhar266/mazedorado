# Mazedorado Roadmap

Last updated: 25 December 2026. This is a proposal; change anything that does not match your goals.

| Version | What it is | State |
|---|---|---|
| Mazedorado 1 | 2D engine in C++17, SDL2 and Lua | This repository |
| Mazedorado 2 | General purpose **2D** engine | Planned |
| Mazedorado 3 | **3D** engine, built on the core of version 2 | Later |

"General purpose" here means that one engine can make a shooter, a platformer, an RPG or a puzzle game **without changing C++ code**.

## Principles

1. A game is data and scripts. The engine knows nothing about tanks, enemies or projectiles.
2. The engine is a library. Games and the editor are programs that use it.
3. Build a feature when a sample game needs it.
4. Every milestone ends with something that runs, on Linux, Windows and macOS.
5. Keep 2D specific code out of the core, so version 3 can reuse it.

## Mazedorado 2

### What to change from version 1

| Version 1 today | Version 2 |
|---|---|
| Makefile for Linux, zipped libraries for Windows | CMake with vcpkg or FetchContent, and CI on all three systems |
| SDL2 | SDL3 (with SDL3_image, SDL3_ttf, SDL3_mixer) |
| Game rules in C++ (damage, projectiles, groups such as `enemies`) | Game rules in Lua |
| Lua can only move and rotate entities | Lua can create and destroy entities, use input, events, audio and scenes |
| Levels hard coded as `Level1.lua`, `Level2.lua` | Scene files that load and unload at runtime |
| Custom map text format, one digit per tile coordinate | Tiled (`.tmj`) maps with layers |
| Frame rate not limited | Fixed time step for logic, separate rendering |
| Input handled as raw key presses | Named actions (`jump`, `fire`) mapped to keyboard and gamepad |
| Component pools use hash maps | Sparse set storage (or adopt EnTT) |
| Log prints every component change and keeps all of it | Log levels and a size limit |
| No automated tests | Unit tests for the core, a headless smoke test in CI |

### Layout

```
engine/
  core/       logging, memory, time, events, math
  platform/   window, input, files (SDL3)
  ecs/        entities, components, systems
  assets/     loading, handles, hot reload
  render2d/   sprites, batching, camera, text, tilemaps
  physics2d/  Box2D wrapper
  audio/      sounds and music
  script/     Lua bindings
  scene/      scene format, loading, saving
editor/       Dear ImGui based editor
samples/      one folder per sample game
tests/
docs/
```

### Milestones

| # | Milestone | Main work | Done when |
|---|---|---|---|
| M0 | Foundation | New repository, CMake, CI, tests, formatting, SDL3 window | A blank window builds and runs on all three systems |
| M1 | Core | Game loop, logging, input actions, asset handles | A sprite moves with keyboard and gamepad at the same speed on any machine |
| M2 | ECS and scenes | Component storage, component registry, scene load and save | A scene saved to a file loads back the same |
| M3 | 2D features | Batched sprites, animation, camera, Tiled maps, Box2D, audio, UI text | A platformer level is playable |
| M4 | Scripting | Full Lua API, script hot reload, clear error messages | The version 1 tank game is rebuilt with no game code in C++ |
| M5 | Editor | Scene view, entity inspector, asset browser, play and stop | A small level is made without editing files by hand |
| M6 | Prove it | Three samples: top-down shooter, platformer, small RPG (dialogue, inventory, save) | All three run on the same engine build |
| M7 | Release | API documentation, tutorial, packaged builds, version 2.0 tag | Someone else makes a small game by following the docs |

M6 is the real test of "general purpose". If a sample needs a C++ change that only it would use, the design needs work.

### Not in version 2

Networking, mobile and console builds, visual scripting and 3D.

## Mazedorado 3

Start after version 2.0 is released.

**Reuse:** core, platform, ECS, assets, audio, scripting, scene format and editor shell.

**New:** 3D renderer, 3D transforms and scene hierarchy, model import, physics and skeletal animation.

| # | Milestone | Done when |
|---|---|---|
| N0 | Renderer on SDL_GPU | A textured, rotating mesh with a free camera |
| N1 | glTF models and materials | An imported model renders with its textures |
| N2 | Lighting and shadows | A scene with sun, point lights and shadows |
| N3 | Physics (Jolt or Box3D) and character controller | A player walks around a level |
| N4 | Skeletal animation | A character blends between idle and run |
| N5 | Editor in 3D | Objects are placed and moved with gizmos |
| N6 | Sample game | A small 3D game is finished and packaged |

### Choices in version 2 that help version 3

- Keep the renderer behind an interface; game code never calls SDL drawing functions.
- Do not assume positions are 2D in the core, scene format or editor inspector.
- Give assets stable IDs, not file paths, in scene files.

## Open decisions

| Decision | Suggestion | Why |
|---|---|---|
| Where version 2 lives | A new repository, `mazedorado2` | Version 1 stays small and readable |
| ECS | Write your own again | Good learning; switch to EnTT if it slows you down |
| Lua version and binding | Lua 5.4 with sol2 at first | It works today; check sol2 support before moving to 5.5 |
| 2D renderer | `SDL_Renderer` behind the interface | Simple now; can move to SDL_GPU later |
| 3D physics | Decide at N3 | Jolt is well established; Box3D was released in 2026 |

## Next steps

1. Confirm that version 2 is 2D only.
2. Decide the open items needed for M0: repository and ECS.
3. Create the repository and do M0.
