# Mazedorado Roadmap

Last updated: 31 December 2026.

| Version | What it is | State |
|---|---|---|
| Mazedorado 1 | 2D engine in C++17, SDL2 and Lua | Done, branch `v1` |
| Mazedorado 2 | General purpose **2D** engine | Released as [2.0.0](https://github.com/mazhar266/mazedorado/releases/tag/v2.0.0) on 30 December 2026. Branch `v2` |
| Mazedorado 3 | General purpose **2D and 3D** engine. Extends version 2, does not replace it | Released as [3.0.0](https://github.com/mazhar266/mazedorado/releases/tag/v3.0.0) on 30 December 2026. On an NVIDIA RTX 3060 Laptop, *Warm by Nightfall* runs at 435 pictures per second and *1971* at 140 to 171. Branch `main` |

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

As of 30 December 2026, when 2.0.0 was released. CI builds the engine and passes all tests on Linux, Windows and macOS. Its machines have no screen, sound or gamepad. The author has also tested version 2 by hand, and it works properly. The "Missing" column lists what is not confirmed separately; hand tests on Windows and macOS belong to it too.

| # | Status | Evidence | Missing |
|---|---|---|---|
| M0 | Met | A green CI run on Linux, Windows and macOS | |
| M1 | Partly met | Tests for input, a simulated gamepad and movement at different frame rates | A try with a real gamepad and on a second machine |
| M2 | Met | `tests/scene`: load, save and load give the same file | |
| M3 | Met | A recorded replay finishes both platformer levels | |
| M4 | Met | Replays of both tank levels; no tank rules in C++ | |
| M5 | Met | `tests/editor` makes, saves, reopens and plays a level through the editor's functions; other tests use its mouse and keyboard input | A person making a level with the mouse |
| M6 | Met | Replays of the shooter, platformer and RPG with the same `maze_player` | |
| M7 | Partly met | API documentation, guide and tutorial are written. The game of the tutorial runs. The packages of 2.0.0 were built, tested and started on all three systems by CI | Someone else following the tutorial |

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

Version 3 is an **extension** of version 2: the same C++20 code base, ECS and Lua scripting. It is not a rewrite. A game can be 2D, 3D, or 3D with a 2D interface on top.

### Scope

| Part | Plan |
|---|---|
| C++20 core, job system, SDL3 platform layer, audio | Keep |
| Own ECS | Keep and extend |
| Lua scripting | Keep; add 3D functions. Game rules stay in Lua, never in C++ |
| `render2d` on `SDL_Renderer`, and Box2D | Keep, so 2D games do not depend on the new renderer |
| Scenes and prefabs | Extend: hierarchy, 3D components, versioned format with migration |
| Assets | Extend: models, materials, shaders and GPU resources |
| Editor | Extend: 3D view, gizmos, inspectors for the new components |
| 3D renderer, Jolt physics, skeletal animation | New modules beside the 2D ones |

**Optional modules**, after 3.0: vehicle physics, terrain with its editor, and procedural environments. Each is its own CMake target that can be switched off, and no engine module may depend on one.

**Not in version 3.0:** mobile and console builds. There are plans for [Android](platforms/android.md), [iPhone and iPad](platforms/ios.md), [Xbox](platforms/xbox.md), [PlayStation 5](platforms/ps5.md) and [Switch 2](platforms/switch-2.md), with an [overview](platforms/README.md) of the order and the common work.

**Not in version 3:** a system for realistic digital humans, and tools for film, virtual production or industrial simulation.

### Compatibility with version 2

- Every version 2 project runs without changes: scenes, prefabs, manifests, `project.json` and Lua scripts.
- The version 2 samples and their replays stay in CI and pass on every change, from the first milestone to the release.
- New file formats get a higher `version` number. The loader still reads version 1 files; the loaders of version 2 accept only `"version": 1`, so this is new work. Saving an old file from the editor must not change what it means.
- 2D and 3D rendering stay separate modules. Moving `render2d` onto the new renderer is a later decision, and only if the 2D replays and pictures stay the same.

### Coordinates and units

2D keeps its rules. 3D gets its own, chosen to match glTF and Jolt so that models and physics need little or no conversion:

| | 2D (as in version 2) | 3D |
|---|---|---|
| Axes | x right, y **down**; z only for draw order | Right-handed, y **up**; a camera looks along -z |
| Unit | One pixel at zoom 1 | One metre |
| Angles in files and Lua | Degrees, positive looks clockwise | Degrees, positive by the right-hand rule |
| Rotation inside the engine | Angle about z | Quaternion |
| Gravity | Pixels per second², `units_per_meter` converts | Metres per second² |

- A scene is either 2D or 3D and says so in its file. Version 1 files are 2D.
- `Transform` already has three axes for position, rotation and scale, so both kinds use it. The three angles mean `Ry * Rx * Rz`: first roll, then pitch, then yaw.
- Conversion happens in as few places as possible: at model import, and where a 3D position is turned into screen coordinates for 2D interface elements. No other module converts.
- Physics, scripts, scene files and the editor all use the units of the scene. Tests check each boundary.

### Rendering approach

Write your own renderer on top of **NRI** (NVIDIA Render Interface, MIT licence). It gives one C++ interface over Vulkan, Direct3D 12 and Metal, including ray tracing and mesh shaders.

SDL_GPU, suggested earlier, is not enough: it has no ray tracing, mesh shaders or bindless resources. SDL3 stays for windows, input and audio.

- **Shaders:** write once in Slang, compile for each graphics API.
- **Render graph:** every pass declares what it reads and writes; the engine orders passes and manages GPU memory and barriers.
- **Feature detection:** check the GPU at startup and fall back to a simpler path when a feature is missing.
- **Metal:** NRI's native backend needs macOS 26 or newer, so 3.0 uses Vulkan through MoltenVK, which also covers older systems.

**What the prototype of N1 showed:** NRI and Slang are kept. Vulkan runs on Linux, Direct3D 12 on Windows, and Vulkan through MoltenVK on macOS 13.3 and newer. On macOS there are no mesh shaders, no ray tracing, no indirect draws with a count and, on virtual Macs, no times of the graphics card; every feature has a way without them. The native Metal backend comes later.

`render2d` draws with `SDL_Renderer`, which cannot draw into a picture made by NRI. So there is a second implementation of the 2D renderer interface on NRI. It draws everything in 3D projects, and also the panels of the editor there.

### Graphics features

"All new graphics technologies" keeps growing, so this is the list that counts. Add to it as needed.

| Tier | Features | Needed for |
|---|---|---|
| 1. Basics | PBR materials, many lights (clustered), cascaded shadows, HDR, bloom, tone mapping, anti-aliasing (TAA), ambient occlusion | Version 3.0 |
| 2a. GPU driven, first steps | Instancing, bindless resources, compute culling, indirect drawing | Version 3.0 |
| 2b. GPU driven, advanced | Mesh shaders and meshlets, async compute | Version 3.x |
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

Particles, animation blending and inverse kinematics, navigation meshes and AI behaviour, 3D audio, game UI and save data.

### Milestones

N0 to N2 were checkpoints: the work after them started only when they were met on the machines of CI.

| # | Milestone | Done when |
|---|---|---|
| N0 | **Compatibility** | All version 2 samples, scripts and scenes run unchanged in the version 3 code, and CI checks it on every change |
| N1 | **Rendering portability** | A prototype draws a textured, rotating mesh with NRI and Slang shaders on real machines with Vulkan, Direct3D 12 and Metal. Text and an ImGui window are drawn on top. The supported macOS versions and GPU features are written down, and NRI is confirmed or replaced |
| N2 | **3D architecture** | Coordinates, units and conversions are documented and tested; parent and child transforms work; a 3D scene saves and loads back the same; the formats for models and materials are described |
| N3 | Render graph and 3D renderer | The mesh of N1 is drawn from a scene file, through the render graph, with a free camera on all three systems |
| N4 | glTF models and PBR materials | An imported model renders with its textures |
| N5 | Lighting, shadows and post processing (tier 1) | A scene with sun, many point lights and shadows |
| N6 | Jolt physics and character controller | A player walks around a level, controlled by Lua |
| N7 | Culling, level of detail and streaming | A large scene stays within its frame time budget |
| N8 | GPU driven rendering (tier 2a) | 100,000 objects drawn with culling done on the GPU |
| N9 | Skeletal animation and particles | A character blends between idle and run |
| N10 | Editor in 3D | Objects are placed and moved with gizmos; 2D projects still open and save as before |
| N11 | Sample game | A small 3D game without its own C++ is finished and packaged (version 3.0) |
| N12 | Advanced GPU driven rendering (tier 2b) | The scene of N8 can use mesh shaders where the GPU has them, with a measured gain |
| N13 | Ray tracing (tier 3) | Ray traced effects can be switched on and off in the sample |
| N14 | Upscaling (tier 4) | The sample runs with an upscaler on supported GPUs |

### Status

As of 30 December 2026. CI builds the engine and passes all tests on Linux, Windows and macOS. **Its machines have no graphics card.** Linux draws with Mesa's lavapipe and Windows with WARP: both are software drivers, where the processor does the work. macOS draws on a virtual Mac through MoltenVK. So CI checks the pictures, but not the speed or the drivers of real graphics cards. Two were tried by hand with the sample *1971*: an NVIDIA RTX 3060 Laptop with Direct3D 12 on Windows, and, with the first version of the game, the AMD Radeon of a Ryzen 7 7730U with Vulkan on Linux; the numbers are in [its benchmark](../samples/1971/BENCHMARK.md). Nothing is known about Intel and Apple. "Met" in this table means: with this limit.

| # | Status | Evidence | Missing |
|---|---|---|---|
| N0 | Met | The five games of version 2 with their replays, and `tests/compat`, are unchanged and pass on every change | |
| N1 | Partly met | `maze_gpu_demo` and `tests/gpu` draw on all three systems, with text and an ImGui window on top; Vulkan without validation messages. *1971* ran on real cards with Direct3D 12 (NVIDIA) and Vulkan (AMD) | A run on a real Mac |
| N2 | Met | `tests/scene`, `tests/compat`: a 3D scene saves and loads back the same. Coordinates and formats are in [architecture.md](architecture.md) | |
| N3 | Partly met | `tests/render3d` draws scenes through the render graph on all three systems; *1971* does it on real cards with Windows and Linux | A run on a real Mac |
| N4 | Met | `tests/model`, `tests/render3d`: glTF models with textures; damaged files give errors | |
| N5 | Met | Sun, point and spot lights with shadows, HDR, bloom, ambient occlusion and temporal anti-aliasing in `tests/render3d` and in the sample game | |
| N6 | Met | Fenn walks, jumps, pushes and rides through the level of Warm by Nightfall, controlled by Lua | |
| N7 | Partly met | Culling, levels of detail, instancing; textures and models load in the background and are uploaded a part per frame. *1971* stays under 9 ms in 99 of 100 pictures on an RTX 3060 Laptop, in 1920 x 1080 on High | Parts of a scene are not loaded and unloaded while walking |
| N8 | Partly met | `gpu_culling` gives the same picture as culling on the processor. A test with 100,000 objects can be started by hand | A measured gain on a real card; until then it is off by default |
| N9 | Met | `tests/animation3d`: blending, mixes, overlays and events; particles in `tests/render3d`. Particles are calculated on the processor | |
| N10 | Partly met | `tests/editor3d` makes, saves and plays a 3D level through the editor; the tests of 2D projects pass | A person making a 3D level with the mouse |
| N11 | Partly met | Warm by Nightfall, without C++ of its own. A replay plays it from the title to the end. Packages for all three systems start it in CI, and 3.0.0 is released. On an RTX 3060 Laptop with Direct3D 12 the whole recorded game, 14,700 pictures in 1920 x 1080 on High, took 2.30 ms per picture on average, which is 435 per second; the goal was 60 | A person who plays it to the end |

N12 to N14 are not started; they belong to version 3.x.

### After 3.0

What the review before the release candidate left for later, in this order:

1. **Physics joints in 3D**: hinge, slider, fixed, spring; for doors, wheels and ropes.
2. **Text and pictures that stand in the 3D world**, such as labels over heads. `"space": "world"` is reserved for them in 3D scenes.
3. **Reflections of what is outside of the picture.** Smooth surfaces mirror what the camera sees, and the sky.
4. **Occlusion culling.** Light that bounces is done.
5. **Root motion.** Inverse kinematics for feet and hands, and additive animations are done.
6. **Navigation and paths** for 3D characters.
7. **A memory limit for Lua** and a stop for slow library calls (also on the list after 2.0).
8. **Export from the editor**: a button that makes a game folder with the player, the project, the licences and a launcher.
9. **Undo for material changes** in the editor, and thumbnails of models in the asset list.
10. **Linux package as AppImage or Flatpak**, and signed programs for Windows and macOS. Also a package for Macs with an Intel processor, if the libraries allow it.
11. **Ambient occlusion at silhouettes**: a weak dark rim on round things in front of the sky.
12. **The first picture prepared behind the loading bar**: the bar is full before the graphics card has made the pipelines of the scene, and then stands still until the first picture is drawn. Making them while the bar is up would use this time.
13. **The trail behind moving things with `"upscaling": "simple"`.** The filter (`temporalFragment` in `post.slang`) only limits the colours of the last pictures to those around. In front of a pattern a faint trail stays behind things that move, and what moves by parts of a pixel gets soft. `"temporal"` has the correction (`upscaleFragment`: `was_covered`, the limits in red, green and blue, the shorter memory with sharper samples, and the detection of a cut), and the test "a body with joints that walks past" shows both. Using it for `"simple"` as well changes the pictures of finished games behind moving things, so that is for the author to decide. A project can also set `"temporal"` today.
14. **`warm-by-nightfall` does not draw the same picture every time**: at frames 300 and 900 of its recorded game, one of two pictures appears; at frame 300 they differ by two sparks. The game itself runs the same.
15. **The saved quality known before the first loading.** The scripts of a game set it after the pictures have been loaded; if its `texture_detail` is not that of `project.json`, all pictures are loaded a second time. In the game 1971 on High, that takes about 1.6 s and leaves half-empty blocks of memory: 1,905 instead of 1,541 MB, measured with the software driver.

16. **MoltenVK on the Mac replaced.** Khronos has deprecated it. NRI's own Metal part (macOS 26 and newer) is the likely follower, see [iPhone and iPad](platforms/ios.md#the-graphics-question).

### Choices in version 2 that help version 3

- Keep the renderer behind an interface; game code never calls SDL drawing functions.
- Do not assume positions are 2D in the core, scene format or editor inspector.
- Give assets stable IDs, not file paths, in scene files.

## Decisions

| Decision | Choice | State |
|---|---|---|
| Version 2 scope | 2D only | Decided |
| Where version 2 lives | Branch `v2` of this repository; version 1 is on `v1` | Decided |
| ECS | Write your own again | Decided |
| 3D physics | Jolt | Decided |
| Version 3 approach | Extend version 2; no rewrite and no new ECS | Decided |
| Version 3 scope | General purpose 2D and 3D game engine, desktop only; no film or industrial tools | Decided |
| 2D in version 3 | Keep `render2d` and Box2D beside the 3D modules | Decided |
| 3D coordinates | Right-handed, y up, metres; rotation `Ry * Rx * Rz` in degrees; reversed depth | Decided |
| Where version 3 lives | Branch `main`. The branch `v3` holds the state in which it was merged | Decided |
| 3D projects | `project.json` says `"dimension": "3d"`; then the 3D renderer draws everything, also 2D scenes and elements. 2D projects keep `SDL_Renderer` | Decided |
| File versions | A file is version 2 only when it uses something new; version 2 names its dimension | Decided |
| Vendor SDKs (DLSS, XeSS) | Not included: their terms have to be accepted by the person who publishes a game | Decided |
| Licence | MIT, so that people can make closed games and sell them. Libraries must allow that too | Decided |
| Reference PC for speed | NVIDIA RTX 3060: the sample game of 3.0 runs at 60 frames per second in 1920 x 1080 | Decided, and met on 30 December 2026 |
| 3D rendering | Own renderer on NRI, shaders in Slang, compiled while the engine is built | Decided in N1 |
| Graphics APIs | Vulkan on Linux, Direct3D 12 on Windows (Vulkan can be chosen), Vulkan through MoltenVK on macOS 13.3 and newer | Decided |
| Results of recorded games | The same on all systems: no fused multiply-add in our code | Decided |
| Packages for macOS | Apple silicon only | Decided for 3.0 |
| Consoles and phones | Common groundwork first, then Android, iOS, Xbox, PlayStation 5, Switch 2. Everything under a non-disclosure agreement stays in private repositories | Proposed |
| Lua version and binding | Lua 5.4 with sol2 at first; check sol2 support before 5.5 | Decided |
| 2D renderer | `SDL_Renderer` behind the interface | Decided |
| Networking | Not planned; say if version 3 needs multiplayer | Open |

The design of the engine is described in [architecture.md](architecture.md).
