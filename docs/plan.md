# Mazedorado Roadmap

Last updated: 25 December 2026. This is a proposal; change anything that does not match your goals.

| Version | What it is | State |
|---|---|---|
| Mazedorado 1 | 2D engine in C++17, SDL2 and Lua | Done, branch `v1` |
| Mazedorado 2 | General purpose **2D** engine | In progress, branch `main` |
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
| Component pools use hash maps | Your own sparse set storage |
| Log prints every component change and keeps all of it | Log levels and a size limit |
| No automated tests | Unit tests for the core, a headless smoke test in CI |

### Layout

```
engine/
  core/       logging, memory, time, events, math, jobs, profiling
  platform/   window, input, files (SDL3)
  ecs/        entities, components, systems
  assets/     loading, handles, hot reload
  render2d/   sprites, batching, camera, text, tilemaps
  physics2d/  Box2D wrapper
  audio/      sounds and music
  script/     Lua bindings
  scene/      scene format, loading, saving
  runtime/    engine loop, project file, the maze_player program
editor/       Dear ImGui based editor
samples/      one folder per sample game
tests/
docs/
```

### Milestones

| # | Milestone | Main work | Done when |
|---|---|---|---|
| M0 | Foundation | CMake, CI, tests, formatting, SDL3 window | A blank window builds and runs on all three systems |
| M1 | Core | Game loop, logging, input actions, asset handles, job system, profiler | A sprite moves with keyboard and gamepad at the same speed on any machine |
| M2 | ECS and scenes | Component storage, component registry, scene load and save | A scene saved to a file loads back the same |
| M3 | 2D features | Batched sprites, off-screen culling, animation, camera, Tiled maps, Box2D, audio, UI text | A platformer level is playable |
| M4 | Scripting | Full Lua API, script hot reload, clear error messages | The version 1 tank game is rebuilt with no game code in C++ |
| M5 | Editor | Scene view, entity inspector, asset browser, play and stop | A small level is made without editing files by hand |
| M6 | Prove it | Three samples: top-down shooter, platformer, small RPG (dialogue, inventory, save) | All three run on the same engine build |
| M7 | Release | API documentation, tutorial, packaged builds, version 2.0 tag | Someone else makes a small game by following the docs |

M6 is the real test of "general purpose". If a sample needs a C++ change that only it would use, the design needs work.

### Status

As of 25 December 2026. CI builds the engine and passes all tests on Linux, Windows and macOS. Its machines have no screen, sound or gamepad: **nobody has played the games or used the editor by hand on Windows or macOS yet**.

| # | Status | Evidence | Missing |
|---|---|---|---|
| M0 | Met | A green CI run on Linux, Windows and macOS | |
| M1 | Partly met | Tests for input, a simulated gamepad and movement at different frame rates | A try with a real gamepad and on a second machine |
| M2 | Met | `tests/scene`: load, save and load give the same file | |
| M3 | Met | A recorded replay finishes both platformer levels | |
| M4 | Met | Replays of both tank levels; no tank rules in C++ | |
| M5 | Met | `tests/editor` makes, saves, reopens and plays a level through the editor's functions; other tests use its mouse and keyboard input | A person making a level with the mouse |
| M6 | Met | Replays of the shooter, platformer and RPG with the same `maze_player` | |
| M7 | Not met | API documentation, guide and tutorial are written. The game of the tutorial runs | Someone else following the tutorial; tested packages for all three systems; the 2.0 tag |

### After 2.0

Left out of 2.0 on purpose, in this order. The documentation names each limit.

1. **Text input** for players, such as typing a name, with input methods for Bengali, Chinese and others. Also colour emoji. Showing text in all scripts is part of 2.0.
2. **A memory limit for Lua**, and a way to stop slow library calls such as a bad `string.find` pattern.
3. **More of Tiled**: animated tiles, tileset drawing offset, and the points of polygon objects.
4. **Camera rotation.**
5. **Backgrounds in screen space** that are drawn behind the world. For now a script moves the background with the camera, as in the platformer sample.
6. **A short Lua function to set z.** For now: `entity:set("Transform", { position = { x, y, z } })`.

### Not in version 2

Networking, mobile and console builds, visual scripting and 3D.

## Mazedorado 3

Start after version 2.0 is released.

**Reuse:** core, platform, ECS, assets, audio, scripting, scene format and editor shell.

**New:** 3D renderer, 3D transforms and scene hierarchy, model import, Jolt physics and skeletal animation.

### Rendering approach

Write your own renderer on top of **NRI** (NVIDIA Render Interface, MIT licence). It gives one C++ interface over Vulkan, Direct3D 12 and Metal, including ray tracing and mesh shaders.

SDL_GPU, suggested earlier, is not enough: it has no ray tracing, mesh shaders or bindless resources. SDL3 stays for windows, input and audio.

- **Shaders:** write once in Slang, compile for each graphics API.
- **Render graph:** every pass declares what it reads and writes; the engine orders passes and manages GPU memory and barriers.
- **Feature detection:** check the GPU at startup and fall back to a simpler path when a feature is missing.
- **Metal:** NRI's native backend needs macOS 26 or newer. Check early that ray tracing and mesh shaders work there; NRI's documentation does not confirm it.

### Graphics features

"All new graphics technologies" keeps growing, so this is the list that counts. Add to it as needed.

| Tier | Features | Needed for |
|---|---|---|
| 1. Basics | PBR materials, many lights (clustered), cascaded shadows, HDR, bloom, tone mapping, anti-aliasing (TAA), ambient occlusion | Version 3.0 |
| 2. GPU driven | Bindless resources, compute culling, indirect drawing, mesh shaders and meshlets, async compute | Version 3.0 |
| 3. Ray tracing | Ray traced shadows, reflections and global illumination, denoising, optional path tracer | Version 3.x |
| 4. Upscaling | DLSS, FSR, XeSS, frame generation (each vendor SDK has its own licence) | Version 3.x |
| Watch list | Work graphs, neural rendering, virtualized geometry | Decide later |

### Optimization techniques

| Area | Techniques |
|---|---|
| Culling | Frustum, back face, occlusion (Hi-Z), distance, small object, meshlet, light |
| Geometry | Level of detail, instancing, batching, mesh and vertex cache optimization, impostors |
| Textures and memory | Mipmaps, BC and ASTC compression, streaming, custom allocators, object pools |
| CPU | Job system across cores, cache friendly ECS data, spatial structures (BVH, grid) |
| World | Asynchronous loading, scene streaming, sleeping distant objects |
| Measuring | CPU and GPU profiler (Tracy), graphics debugger (RenderDoc, PIX, Xcode), frame time budgets |

Measure before optimizing: each technique needs a test scene that shows the gain.

### Other engine systems

Particles (on the GPU), animation blending and inverse kinematics, navigation meshes and AI behaviour, 3D audio, game UI and save data.

### Milestones

| # | Milestone | Done when |
|---|---|---|
| N0 | NRI, shaders and render graph | A textured, rotating mesh with a free camera on all three systems |
| N1 | glTF models and PBR materials | An imported model renders with its textures |
| N2 | Lighting, shadows and post processing (tier 1) | A scene with sun, many point lights and shadows |
| N3 | Jolt physics and character controller | A player walks around a level |
| N4 | Culling, level of detail and streaming | A large scene stays within its frame time budget |
| N5 | GPU driven rendering (tier 2) | 100,000 objects drawn with culling done on the GPU |
| N6 | Skeletal animation and particles | A character blends between idle and run |
| N7 | Editor in 3D | Objects are placed and moved with gizmos |
| N8 | Sample game | A small 3D game is finished and packaged (version 3.0) |
| N9 | Ray tracing (tier 3) | Ray traced effects can be switched on and off in the sample |
| N10 | Upscaling (tier 4) | The sample runs with an upscaler on supported GPUs |

### Choices in version 2 that help version 3

- Keep the renderer behind an interface; game code never calls SDL drawing functions.
- Do not assume positions are 2D in the core, scene format or editor inspector.
- Give assets stable IDs, not file paths, in scene files.

## Decisions

| Decision | Choice | State |
|---|---|---|
| Version 2 scope | 2D only | Decided |
| Where version 2 lives | Branch `main` of this repository; version 1 is on `v1` | Decided |
| ECS | Write your own again | Decided |
| 3D physics | Jolt | Decided |
| 3D rendering | Own renderer on NRI | Proposed |
| Lua version and binding | Lua 5.4 with sol2 at first; check sol2 support before 5.5 | Decided |
| 2D renderer | `SDL_Renderer` behind the interface | Decided |
| Networking | Not planned; say if version 3 needs multiplayer | Open |

The design of version 2 is described in [architecture.md](architecture.md).
