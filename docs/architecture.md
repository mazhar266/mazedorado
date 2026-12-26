# Architecture

Mazedorado is a set of C++20 libraries and two programs built on them: `maze_player`, which runs any game, and the editor. A game is a folder with data and Lua scripts; it contains no C++.

Related documents: [Lua API](lua-api.md), [components](components.md), [roadmap](plan.md).

## Modules

Each module is a folder in `engine/`, one CMake target `maze_<module>` with the alias `maze::<module>`, and public headers in `include/maze/<module>/`. Private headers and sources are in `src/`. A module may use only the modules listed in its row.

| Module | Contents | Uses | Third-party |
|---|---|---|---|
| `core` | results, math, JSON, asset IDs, log, time, events, jobs, profiler | - | nlohmann/json (public) |
| `platform` | window, input, files, save store | core | SDL3 |
| `ecs` | registry, component registry, Transform, Name, Tags | core | - |
| `assets` | manifest, loading, handles, hot reload | core, platform | - |
| `scene` | scene and prefab format, scene switching | core, ecs, assets | - |
| `render2d` | renderer interface, sprites, animation, camera, text, tilemaps; `text.hpp` splits text into visible characters | core, platform, ecs, assets | SDL3, SDL3_image, SDL3_ttf, HarfBuzz, SheenBidi, libunibreak |
| `physics2d` | Box2D wrapper | core, ecs, assets, render2d (tilemap data, debug drawing) | Box2D |
| `audio` | sounds and music | core, ecs, assets | SDL3, SDL3_mixer |
| `script` | Lua API and script components | all above | Lua, sol2 |
| `gpu` | graphics card: device, swap chain, buffers, textures, pipelines, shaders | core, platform | NRI, Slang (build only), SDL3 |
| `model` * | glTF models, materials and images as data in memory | core, assets | cgltf, meshoptimizer |
| `physics3d` * | Jolt wrapper, character controller | core, ecs, assets, model | Jolt |
| `animation3d` * | skeletal animation | core, ecs, assets, model | - |
| `render3d` | 3D components, camera; the renderer * and the second implementation of `Renderer2D` * | core, platform, ecs, assets, gpu, model, animation3d, render2d | - |
| `runtime` | `Engine`, `project.json`, the `maze_player` program | all above | - |

Rows with * are not written yet: [3D modules](#3d-modules) is their contract. The CMake option `MAZE_ENABLE_3D` (default ON) builds the modules from `gpu` to `render3d`. With OFF, everything else builds and runs all 2D projects.

`runtime` is owned by the core developer. Third-party libraries other than nlohmann/json are linked privately: their headers do not appear in public headers.

`core`, `platform`, `ecs`, `assets` and `scene` serve 2D and 3D alike and depend on neither. The engine has no game rules: no health, damage, enemies or projectiles.

Conventions:

- Functions that can fail return `Result<T>`. Exceptions from libraries are caught inside the module.
- Coordinates in 2D are world units (one unit is one pixel at zoom 1), y down. Angles are degrees, positive looks clockwise. Times are seconds. For 3D see [Coordinates](#coordinates).
- Private members in public headers belong to the module's developer. The public part is the contract.

## 2D and 3D

A **project** and each of its **scenes** say whether they are 2D or 3D.

- A project with `"dimension": "3d"` draws everything with the 3D renderer and may have scenes of both kinds. Other projects use `SDL_Renderer`, know no 3D components, and work exactly as in version 2. The choice is made once, at the start: the two renderers cannot share a window, and textures and fonts belong to one of them.
- A scene with `"dimension": "3d"` runs the 3D world. In a 2D scene Box2D and the 2D camera run, also in a 3D project.
- In a 3D scene, `Sprite`, `Shape` and `Text` lie on top of the 3D picture and are placed in screen units. Set `"space": "screen"`: `world` looks the same today, but is kept for signs that stand in the 3D world.
- A component can be limited to one kind of scene (`only_in` in the component registry). A scene, `create_entity` and `spawn_prefab` refuse it in the other kind.
- A 3D project on a computer without a usable graphics card does not start; the error gives the reason, and `maze_player` ends with exit code 1. A request for a 3D scene in a 2D project is an error in the log, and the current scene stays.

`Engine` knows the 3D modules only through `Graphics3D` and `World3D` in `runtime/systems3d.hpp`. `src/systems3d.cpp` is the one place that connects them. Tests use their own implementation (`EngineConfig::graphics_3d`), so they need neither a graphics card nor the 3D modules.

### Coordinates

| | 2D scene | 3D scene |
|---|---|---|
| Axes | x right, y down, z only for draw order | right-handed, y up; forward is -z |
| Unit | pixel at zoom 1 | metre |
| Angles in files, Lua and `Transform` | degrees about z, positive looks clockwise | degrees, positive by the right-hand rule |
| Three angles `[x, y, z]` | only z | `R = Ry * Rx * Rz`: first roll about z, then pitch about x, then yaw about y |
| In C++ | `Transform` | `Pose` with a quaternion (`math3d.hpp`) |

Matrices are stored by columns and multiply column vectors. Clip space has y up and a reversed depth: 1 at the near plane, 0 at infinity. Clear depth to 0 and test with "greater or equal".

Values change their meaning only in these places. No other code converts:

| Where | What |
|---|---|
| `to_pose`, `to_transform` in `ecs/hierarchy.hpp` | angles and quaternion |
| `View3D` in `core/math3d.hpp` | 3D positions to screen units (y down) and back to a ray |
| `gpu` | y direction of clip space on Vulkan |
| model import in `model` | options `scale` and `rotation` of the manifest. glTF has the same axes and units |
| `physics2d` | world units and Box2D's metres. Jolt has the same axes and units as the engine |

glTF says that the front of a model is +z, while forward in the engine is -z. Import does not turn models by itself; use `"rotation": [0, 180, 0]` in the manifest where it matters.

### Parents and children

Any entity can have one parent (`Registry::set_parent`), in 2D and 3D. `Transform` is then relative to the parent.

- `world_transform` in `ecs/hierarchy.hpp` gives the place in the world, `set_world_transform` sets it. For an entity without parent both are `Transform` itself.
- World = parent combined with local, from the top down: positions are scaled, turned and moved; rotations are combined; scales are multiplied. Skew, which a matrix would get from a turned child below a parent with different scales per axis, is left out. Rendering and physics use the same rule, and it can always be reversed.
- Entities between them that have no `Transform` change nothing. In 2D, z is added too, so a child is drawn above its parent when its z is positive.
- A circle is an error. `Registry::children` is sorted by index, which is the order of the scene file.
- Destroying a parent destroys everything below it, children first, so that a handler of `on_remove` still finds the parents. `queue_destroy` marks all of them at once.
- `set_parent` with `KeepWorld::Yes` keeps the entity where it is in the world, also between two steps.
- Between steps, each entity is mixed from its own `PreviousTransform` and `Transform`, and the results are combined. `interpolated_transform` does this for 2D, `WorldPoses` for all entities of a 3D frame with slerp.
- There is no stored world transform that could be out of date. Systems that need many of them make their own list, parents first (`Registry::hierarchy`).

Not done yet in 2D: `physics2d`, cameras with `follow`, and `entity_bounds` still take `Transform` as the place in the world. Use a `RigidBody`, `Collider`, `Tilemap` with collision, or an entity that a camera follows only without a parent.

## Frame order

`Engine::frame()`:

1. Read system events into `Input`.
2. `JobSystem::pump_main`, `AssetManager::update` (finishes loaded assets, hot reload).
3. Run 0 to 5 fixed steps (default 60 per second, `FixedTimestep`).
4. `AudioSystem::update`.
5. Draw: `render_scene` with interpolation, colliders if switched on, the overlay, then `present`.

One step in play mode:

1. `SceneManager::update`: switches the scene if a requested one is ready.
2. `Input::begin_step`.
3. `store_previous_transforms`.
4. Systems of phase `BeforeScripts`.
5. `ScriptSystem::update`: `on_start` of new scripts, timers, `on_update`.
6. `Registry::flush_destroyed`.
7. Systems of phase `BeforePhysics`, then `PhysicsWorld::step`.
8. `ScriptSystem::dispatch_contacts`.
9. Systems of phase `AfterPhysics`.
10. `update_animations`, `ScriptSystem::dispatch_animations`.
11. `ScriptSystem::late_update`: `on_late_update`.
12. `update_cameras`.
13. `Registry::flush_destroyed`.

In a 3D scene the same steps run, with these differences:

- Step 7: `World3D::step_physics` instead of `PhysicsWorld::step`.
- Step 8: `World3D::dispatch_contacts`.
- Step 10: after `update_animations` also `World3D::step_animations`; then `ScriptSystem::dispatch_animations` and `World3D::dispatch_animations`.
- Step 12: nothing. A 3D camera is moved by scripts or its parent.
- Drawing: `World3D::draw` first, then `render_scene` for the 2D elements on top, then the overlay.

While paused, steps 3, 4, 6 to 10 and 12 are skipped and time stands still, except that `flush_destroyed` always runs at step 13. In steps 5 and 11 only scripts with `runs_when_paused` run. In edit mode a step does only 1 and 2.

Drawing happens between two steps: `render_scene` mixes `PreviousTransform` and `Transform` using `FixedTimestep::alpha()`. Movement is therefore smooth and has the same speed at any frame rate.

## Entity lifetime

- An entity handle has an index and a generation. A handle to a destroyed entity is never valid again. Check with `Registry::valid`.
- Creation and adding components take effect at once. Physics sees a new body from the next `PhysicsWorld::step`; contacts for it can arrive in the same step.
- During a step, destroy only with `queue_destroy`. The entity goes away at the next `flush_destroyed`. `Registry::destroy` is for code outside steps, such as the editor.
- References to components are valid until a component of that type is added or removed. Do not hold one while calling Lua.
- When looping over a `View` with `each`, do not add or remove the viewed components. Loop over `View::entities()` instead.
- Other systems keep per-entity data (bodies, voices, Lua instances) up to date through `Registry::on_remove`.
- A scene switch destroys every entity. The `Registry` object itself stays, so references to it stay valid. Data that must survive goes into `maze.state` in Lua.
- After `clear`, indices are given out from 0 again, so entities have the order of the scene file.

## Threads

- The main thread owns the registry, Lua, the renderer, audio, the window, the event bus and asset handles.
- Worker threads read and decode files. An asset loader runs on a worker and returns a function that finishes the asset on the main thread, for example by creating a texture.
- Safe from any thread: `log`, `AssetId`, the functions in `files.hpp`, `JobSystem::submit`, `wait`, `parallel_for` and `run_on_main`.
- `parallel_for` may be used to read components, or to write components of different entities, while no entity or component is added or removed.

## Project folder

```
my-game/
  project.json
  assets.json
  scenes/  prefabs/  scripts/  images/  ...
```

Only the names `project.json` and the manifest it points to matter. Every other path comes from the manifest.

Asset paths cannot leave the project folder, and `maze.save` writes only below the user's preference folder for the game. Lua has no `io`, no file functions and no way to start programs. This keeps mistakes small, but it is not a boundary for untrusted games: Lua memory is not limited, and a call of a library function cannot be interrupted. Run only games you trust.

### project.json

```json
{
  "version": 1,
  "name": "Tank Game",
  "id": "tank-game",
  "organization": "mazedorado",
  "window": { "width": 640, "height": 360, "scale": 2, "resizable": true, "fullscreen": false, "vsync": true },
  "clear_color": [21, 21, 21],
  "steps_per_second": 60,
  "assets": "assets.json",
  "start_scene": "scenes/level1",
  "startup_script": "scripts/startup",
  "physics": { "gravity": [0, 0], "units_per_meter": 32, "substeps": 4 },
  "audio": { "master_volume": 1, "sfx_volume": 1, "music_volume": 0.6, "max_voices": 32 },
  "input": {
    "dead_zone": 0.2,
    "actions": {
      "fire": ["key:space", "mouse:left", "pad:south"],
      "quit": ["key:escape"]
    },
    "axes": {
      "move_x": { "negative": ["key:left", "key:a", "pad:dpad_left"],
                  "positive": ["key:right", "key:d", "pad:dpad_right"],
                  "analog": ["pad:left_x"] }
    }
  }
}
```

A 3D project has version 2 and two more keys:

```json
{
  "version": 2,
  "dimension": "3d",
  "physics_3d": { "gravity": [0, -9.81, 0] }
}
```

`dimension` is `"2d"` or `"3d"` and required in version 2. `physics_3d` is only for 3D projects; its default is shown. A 2D project is saved as version 1.

`version`, `name`, `id` and `start_scene` are required. Defaults for the others: 1280 x 720 at scale 1, black, 60 steps, `assets.json`, no startup script, no gravity, full volume, no input. An unknown key is an error.

- `window.width` and `height` are the *virtual resolution*: the screen always has this many screen units. It is scaled to the real window, with bars when the shape differs.
- `id` names the folder for saved games. Changing it loses them.
- `startup_script` runs once before the first scene. Use it to fill `maze.state`.
- Binding names are listed in `input.hpp`.

### Asset manifest

```json
{
  "version": 1,
  "assets": [
    { "id": "textures/tank", "type": "texture", "path": "images/tank.png" },
    { "id": "music/theme", "type": "sound", "path": "music/theme.ogg", "options": { "stream": true } }
  ]
}
```

An ID is a stable name with the characters `a-z 0-9 _ - . /`. Scenes, prefabs and scripts use IDs only, so a file can be moved by changing one line. The ID may look like the path, but nothing depends on that. Paths are relative to the project folder, use `/`, and may not leave it.

| Type | File | Options |
|---|---|---|
| `texture` | PNG, JPG, BMP | `filter`: `"nearest"` (default) or `"linear"` |
| `font` | TTF, OTF | `fallbacks`: asset IDs of fonts for letters that this one does not have |
| `sound` | WAV, OGG, MP3, FLAC | `stream`: `false` (default); `true` for music |
| `animation` | animation JSON, below | |
| `tilemap` | Tiled `.tmj` | |
| `script` | Lua | |
| `scene` | scene JSON | |
| `prefab` | prefab JSON | |
| `model` * | glTF 2.0: `.glb`, `.gltf` | `scale`: number, default 1; `rotation`: three angles in degrees, default `[0, 0, 0]` |
| `material` * | material JSON, below | |
| `image` * | PNG, JPG; `.hdr` | `usage`: `"color"` (default, sRGB), `"data"` (linear), `"normal"`, `"hdr"`; `filter`: `"linear"` (default), `"nearest"`; `wrap`: `"repeat"` (default), `"clamp"` |

Types with * are only for 3D projects and are not implemented yet. `texture` is for 2D elements, `image` for materials and the sky.

Tiled maps and tilesets name their images by path. The loader looks each path up in the manifest, so tileset images need an entry of type `texture`. External `.tsj` tilesets do not need an entry. Some Tiled features are not read; [components.md](components.md#tilemap) lists them.

### Animation file

```json
{
  "version": 1,
  "frame_size": [32, 32],
  "columns": 2,
  "clips": {
    "up":    { "frames": [0, 1], "fps": 10 },
    "death": { "frames": [4, 5, 6], "fps": 8, "loop": false }
  }
}
```

Frame 0 is the top left one, counted row by row. `fps` defaults to 10, `loop` to true.

### Scene file

```json
{
  "version": 1,
  "preload": ["prefabs/bullet", "sounds/shot"],
  "entities": [
    {
      "name": "camera",
      "components": {
        "Transform": { "position": [320, 180] },
        "Camera": { "follow": "player", "bounds": [0, 0, 1600, 1280] }
      }
    },
    {
      "name": "player",
      "tags": ["friendly"],
      "components": {
        "Transform": { "position": [242, 110], "rotation": 90 },
        "Sprite": { "texture": "textures/tank", "layer": 4 },
        "RigidBody": { "fixed_rotation": true },
        "Collider": { "size": [32, 25], "layer": "player" },
        "Script": { "script": "scripts/player", "properties": { "speed": 50 } }
      }
    },
    {
      "prefab": "prefabs/enemy",
      "components": {
        "Transform": { "position": [500, 300] },
        "Script": { "properties": { "health": 50 } }
      }
    }
  ]
}
```

- Every key of an entity is optional. An entity without `Transform` gets none, and is then not drawn or simulated.
- Fields that are left out have their default value. All components, fields and defaults are in [components.md](components.md).
- An unknown key, component or field, or a value of the wrong type, is an error that names the entity and the field. The scene does not load then, and the current scene stays.
- `preload` lists assets that only scripts use. Assets named by component fields, and everything prefabs need, are found automatically. An asset that is not preloaded still works, but appears a few frames late.
- Saving writes all fields, in entity order, so a scene that is loaded and saved twice gives the same file.

Version 2 adds the dimension, parents, and changes to the parts of a prefab:

```json
{
  "version": 2,
  "dimension": "3d",
  "entities": [
    {
      "name": "Car",
      "id": "car",
      "components": { "Transform": { "position": [0, 0, -5] }, "MeshRenderer": { "model": "models/car" } }
    },
    {
      "name": "camera",
      "parent": "car",
      "components": { "Transform": { "position": [0, 2, 6], "rotation": [-10, 0, 0] }, "Camera3D": {} }
    },
    {
      "prefab": "prefabs/robot",
      "id": "robot1",
      "overrides": {
        "head": { "components": { "PointLight": { "intensity": 5 } } },
        "arm/finger": null
      }
    },
    { "name": "hat", "parent": "robot1/head", "components": { "Transform": { "position": [0, 0.3, 0] } } }
  ]
}
```

- `dimension` is `"2d"` or `"3d"` and required in version 2. A version 1 file is 2D.
- `id` names an entity inside its file, with the characters `a-z A-Z 0-9 _ - .`. It must be unique in the file. Names do not have to be, which is why they are not used for parents. Only entities that others refer to need one; saving makes missing ones up from the name.
- `parent` is the `id` of another entity, anywhere in the list. `"robot1/head"` is part `head` of the prefab instance `robot1`. An unknown ID or a circle is an error.
- `overrides` changes parts of a prefab instance, see below.

The version is about what a file uses, not about the program that wrote it. A file without anything new is saved as version 1, which Mazedorado 2.0 can read. It becomes version 2 when it is 3D or has an `id`, `parent`, `overrides`, a component that 2.0 does not have, or a new field of an old component. New components are registered with `.since(2)`, new fields with `{.since = 2}`; such a field is written only when its value is not the default. `SceneSerializer::set_version` does the same for a document in memory.

### Prefab file

One entity: the same form as in a scene, plus `version`, and without `prefab`.

```json
{
  "version": 1,
  "name": "bullet",
  "tags": ["projectile"],
  "components": {
    "Transform": {},
    "Sprite": { "texture": "textures/bullet", "layer": 3 },
    "RigidBody": { "bullet": true, "gravity_scale": 0 },
    "Collider": { "size": [4, 4], "sensor": true },
    "Script": { "script": "scripts/bullet" }
  }
}
```

How an instance's values combine with the prefab:

- `name` and `tags` replace the prefab's when given.
- Each component field that is given replaces the prefab's field as a whole. Arrays are not merged. One exception: a `position` with only x and y keeps the prefab's z.
- `Script.properties` is the exception: it is merged key by key.
- A component set to `null` is removed.
- Saving a scene writes only the differences from the prefab, so later changes to a prefab reach its instances.

A version 2 prefab can have more entities, called parts:

```json
{
  "version": 2,
  "name": "robot",
  "components": { "Transform": {} },
  "children": [
    { "id": "head", "components": { "Transform": { "position": [0, 2, 0] } } },
    { "id": "arm", "parent": "head", "prefab": "prefabs/hand",
      "overrides": { "finger": { "components": { "Transform": { "scale": [2, 2, 2] } } } } }
  ]
}
```

- `children` is a flat list of entities in scene form. Each needs an `id`. Without `parent` it is a child of the prefab's own entity.
- A part can name another prefab. The parts of that one are called `arm/finger`. A prefab that contains itself is an error.
- `overrides` of an instance has the path of a part and what to change: `name`, `tags` and `components`, with the rules above. `null` removes the part and everything below it. A part that the prefab does not have is an error.
- An instance is created with its parts, in the order entity, parts. Saving compares each part with the prefab and writes only differences. A part that was given another parent is written as an entity of its own.
- `dimension` is not written in a prefab: its components decide where it can be used.

## Component registry

`ComponentRegistry` describes each component type: its name, fields, types, limits, and how to read and write it as JSON. Each module has a `register_*_components` function. The scene format, the editor's inspector and the Lua functions `entity:get`, `set` and `add` all work through it, so none of them has code for a specific component.

A C++ program can add its own components, asset types and systems in the `setup` function of `Engine::create`.

`Name`, `Tags`, `EntityId` and `PrefabInstance` are stored as `name`, `tags`, `id` and `prefab` of the entity, and the parent as `parent`. `PreviousTransform` is never stored.

## Asset life

`AssetManager::load` returns a handle at once; the data follows when loading is finished. Components store IDs, and systems look the asset up when they need it. The scene manager holds handles to everything the current scene needs. After a switch, `unload_unused` drops what no handle refers to.

`SceneManager::request` first loads the new scene's assets while the old scene keeps running, and switches when `AssetManager::pending()` is 0.

## Hot reload

The asset manager checks file times twice per second. When a file changed, it loads it again and replaces the data behind the existing handles. If that fails, it logs the error and keeps the old data. Then it emits `AssetReloaded`.

- Textures, fonts, animations, sounds, tilemaps: visible in the next frame. Physics rebuilds the colliders of a changed tilemap.
- Scripts: the functions are replaced and each instance keeps its data. See [lua-api.md](lua-api.md#hot-reload).
- Prefabs: used for the next spawn. Scenes: used for the next load.
- `project.json` and the manifest: read at start only.

## maze_player

```
maze_player <project folder> [options]
  --scene <id>          start with another scene
  --frames <n>          stop after n frames
  --fixed               one step per frame, without waiting for real time
  --hidden              do not show the window
  --input <file>        replay input, see below
  --screenshot <file>   write the last frame as PNG (needs --frames)
  --strict              stop with exit code 3 at the first script error
  --log <level>         trace, debug, info, warn, error
  --no-hot-reload
```

Exit codes: 0 normal end, 1 the project could not be started, 2 wrong command line, 3 script errors with `--strict`. An input file that cannot be read counts as a wrong command line.

An input file drives a game without a person, for tests. Frames count from 0:

```json
[
  { "frame": 10, "binding": "key:right", "value": 1 },
  { "frame": 70, "binding": "key:right", "value": 0 },
  { "frame": 80, "mouse": [100, 50] }
]
```

With `--fixed`, each step first waits until everything that was requested is loaded, so a scene switch always happens in the step after `maze.scene.load` and a replay gives the same result in every run.

Without a display, set `SDL_VIDEODRIVER=dummy` and `SDL_AUDIODRIVER=dummy`. The log also goes to `log.txt` in the preference folder.

## 3D modules

These are drafts that let several people work at the same time. Names and meaning are fixed; a module may add to its header, and its developer updates this section. Everything is in the namespace `maze`, main thread only unless noted.

Decoding and GPU upload are separate: `model` gives plain data, which `physics3d`, `animation3d` and tests can use without a graphics card. `render3d` uploads an asset when it first draws it, and again when `AssetHandle::version` changes.

### Models

glTF 2.0, as `.glb` or `.gltf` with its `.bin` and pictures next to it (read with `AssetSource::read_relative`, so they are watched too).

- Read: triangle meshes with positions, normals, tangents, two UV sets, vertex colours, joints and weights; nodes; skins; animations (step, linear, cubic); metallic-roughness materials; `KHR_materials_emissive_strength`, `KHR_texture_transform`, `KHR_mesh_quantization`, `EXT_meshopt_compression`.
- Missing normals and tangents are made (tangents as MikkTSpace does, or close to it). Indices become 32 bit.
- Ignored with one warning: cameras, lights, morph targets, points and lines, other optional extensions. An extension under `extensionsRequired` that is not read is an error.
- A negative scale of a node keeps its sign; the renderer turns the front side round.

### Material file

```json
{
  "version": 1,
  "base_color": [255, 255, 255, 255],
  "base_color_image": "images/bark",
  "metallic": 0,
  "roughness": 1,
  "metallic_roughness_image": "",
  "normal_image": "images/bark_normal",
  "normal_scale": 1,
  "occlusion_image": "",
  "occlusion_strength": 1,
  "emissive": [0, 0, 0],
  "emissive_strength": 1,
  "emissive_image": "",
  "alpha_mode": "opaque",
  "alpha_cutoff": 0.5,
  "double_sided": false,
  "uv_scale": [1, 1],
  "uv_offset": [0, 0]
}
```

Only `version` is required; the values above, without the images, are the defaults. The meaning is that of glTF. Colours are sRGB from 0 to 255. Images are asset IDs of type `image`: base colour and emissive need the usage `color`, normal maps `normal`, the others `data`; another usage is an error. `metallic_roughness_image` has roughness in green and metallic in blue, `occlusion_image` uses red. `metallic`, `roughness`, `occlusion_strength` and `alpha_cutoff` go from 0 to 1, `normal_scale` and `emissive_strength` are at least 0. `alpha_mode` is `opaque`, `mask` or `blend`.

### model

`maze/model/model.hpp`:

```cpp
enum class ImageUsage { Color, Data, Normal, Hdr };
enum class ImageFilter { Linear, Nearest };
enum class ImageWrap { Repeat, Clamp };
struct ImageData {                       // manifest type "image"; rows from top to bottom, tightly packed
    int width = 0, height = 0;
    bool is_float = false;               // false: 4 x 8 bit per pixel; true: 4 x 32 bit float (Hdr)
    std::vector<std::byte> pixels;       // the full size only; the renderer makes the mip levels
    ImageUsage usage = ImageUsage::Color;
    ImageFilter filter = ImageFilter::Linear;
    ImageWrap wrap = ImageWrap::Repeat;
};

struct ImageRef {                        // at most one of the two is set
    AssetId asset;                       // from a material file
    std::shared_ptr<const ImageData> embedded;   // from a model
    bool empty() const { return asset.empty() && !embedded; }
};
enum class AlphaMode { Opaque, Mask, Blend };
struct MaterialData {                    // manifest type "material"; fields as in the material file
    Vec4 base_color{1, 1, 1, 1};         // linear, like emissive
    Vec3 emissive;                       // multiplied with emissive_strength already
    float metallic = 0, roughness = 1, normal_scale = 1, occlusion_strength = 1, alpha_cutoff = 0.5f;
    ImageRef base_color_image, metallic_roughness_image, normal_image, occlusion_image, emissive_image;
    AlphaMode alpha_mode = AlphaMode::Opaque;
    bool double_sided = false;
    Vec2 uv_scale{1, 1}, uv_offset;
};

struct Vertex {
    Vec3 position, normal;
    Vec4 tangent;                        // w: sign of the bitangent
    Vec2 uv, uv2;
    Color color;                         // linear
};
struct VertexSkin { std::array<std::uint16_t, 4> joints; std::array<float, 4> weights; };
struct MeshLod { std::uint32_t first_index = 0, index_count = 0; float error = 0; };   // error in metres
struct MeshPart {                        // one draw call: a glTF primitive
    std::vector<Vertex> vertices;
    std::vector<VertexSkin> skin;        // empty, or one per vertex
    std::vector<std::uint32_t> indices;  // triangles, front side counter-clockwise; all levels of detail
    std::vector<MeshLod> lods;           // the first is the full mesh
    int material = -1;                   // index in ModelData::materials; -1: the default material
    Aabb bounds;
};
struct Mesh { std::string name; std::vector<MeshPart> parts; Aabb bounds; };
struct ModelNode {
    std::string name;
    int parent = -1;                     // always smaller than the node's own index
    Pose local;                          // the options scale and rotation are in the nodes without parent
    int mesh = -1, skin = -1;
};
struct Skin { std::string name; std::vector<int> joints; std::vector<Mat4> inverse_bind; };
enum class Interpolation { Step, Linear, Cubic };
enum class ChannelPath { Position, Rotation, Scale };
struct AnimationChannel {
    int node = 0;
    ChannelPath path = ChannelPath::Position;
    Interpolation interpolation = Interpolation::Linear;
    std::vector<float> times;            // seconds, rising
    std::vector<Vec4> values;            // rotation: x, y, z, w. Cubic: in-tangent, value, out-tangent for each time
};
struct ModelAnimation { std::string name; float duration = 0; std::vector<AnimationChannel> channels; };

struct ModelData {                       // manifest type "model"
    std::vector<ModelNode> nodes;
    std::vector<Mesh> meshes;
    std::vector<MaterialData> materials; // in file order: the slots of MeshRenderer.materials
    std::vector<std::string> material_names;
    std::vector<Skin> skins;
    std::vector<ModelAnimation> animations;
    Aabb bounds;                         // of all nodes in their rest pose
    int find_node(std::string_view name) const;          // -1 when missing
    int find_animation(std::string_view name) const;
};
// Matrices of all nodes from local poses. Matrices, not Pose: joints of a model may be skewed.
std::vector<Mat4> node_matrices(const ModelData& model, std::span<const Pose> local);

const Mesh& shape_mesh(MeshShape shape); // built-in shapes, see below; any thread
void register_model_assets(AssetManager& assets);        // "image", "material", "model"
```

`MeshShape` moves from `render3d/components.hpp` to `model/shapes.hpp`, because `physics3d` and the editor need the shapes too.

### physics3d

Components, in `maze/physics3d/components.hpp`. All are `only_in(Dimension::Three)` and `since(2)`:

```cpp
enum class BodyType3D { Static, Kinematic, Dynamic };    // names as in 2D
struct RigidBody3D {
    BodyType3D type = BodyType3D::Dynamic;
    float mass = 0;                      // kilograms; 0: from the density of the colliders
    Vec3 velocity;                       // metres per second, in the world
    Vec3 angular_velocity;               // degrees per second about the world's axes
    float linear_damping = 0, angular_damping = 0.05f, gravity_scale = 1;
    bool lock_rotation_x = false, lock_rotation_y = false, lock_rotation_z = false;
    bool continuous = false;             // "bullet" in 2D
};
enum class ColliderShape3D { Box, Sphere, Capsule, Cylinder, Convex, Mesh };
struct Collider3D {
    ColliderShape3D shape = ColliderShape3D::Box;
    Vec3 size{1, 1, 1};                  // full size. Sphere: x is the diameter. Capsule, Cylinder: x diameter, y height
    Vec3 offset;                         // centre relative to the entity
    AssetId model;                       // Convex and Mesh: required
    std::string node;                    // as in MeshRenderer
    float density = 1000;                // kilograms per cubic metre
    float friction = 0.5f, restitution = 0;
    bool sensor = false;
    std::string layer = "default";
    std::vector<std::string> collides_with;              // rules as in 2D
};
struct CharacterController3D {           // an upright capsule that a script moves; no RigidBody3D
    float radius = 0.3f, height = 1.8f;  // the entity's position is at its feet
    float max_slope = 50, step_height = 0.3f;
    float gravity_scale = 1;
    std::string layer = "default";
    std::vector<std::string> collides_with;
    Vec3 velocity;                       // set by the script; after the step, what was left of it
    bool on_ground = false;              // result; not a field in files
};
```

- A `Collider3D` without a body is static. A collider below an entity with `RigidBody3D` is part of that body (nearest one upwards, unless it has its own). `Mesh` is only for static and kinematic bodies.
- Bodies live in the world. For an entity with a parent, `physics3d` reads `world_pose` and writes back with `set_world_transform`, parents before children.
- Rules for changes by the game, contacts, sensors and layers are those of `physics2d`. `Transform` scale multiplies size and offset.

`maze/physics3d/physics_world.hpp`:

```cpp
struct ContactEvent3D {
    enum class Kind { Begin, End };
    Kind kind = Kind::Begin;
    Entity a, b;                         // the entities of the colliders, not of the bodies; b can be a character
    bool sensor = false;
    Vec3 point, normal;                  // from a to b; Begin without sensor only
    float speed = 0;                     // metres per second towards each other
};
struct QueryFilter3D { std::vector<std::string> layers; Entity ignore; bool sensors = false; };
struct RayHit3D { Entity entity; Vec3 point, normal; float distance = 0; };

class PhysicsWorld3D {
public:
    PhysicsWorld3D(Registry& registry, AssetManager& assets, JobSystem& jobs, Vec3 gravity);
    ~PhysicsWorld3D();
    void step(float dt);
    std::span<const ContactEvent3D> contacts() const;    // of the last step, in an order that is the same in every run
    void apply_impulse(Entity e, Vec3 impulse);          // newton seconds, at the centre of mass
    void apply_impulse_at(Entity e, Vec3 impulse, Vec3 point);
    void apply_force(Entity e, Vec3 force);              // newton, for the next step
    void apply_torque(Entity e, Vec3 torque);            // newton metres, for the next step
    float mass(Entity e) const;
    void set_gravity(Vec3 gravity);
    Vec3 gravity() const;
    std::optional<RayHit3D> raycast(Vec3 from, Vec3 to, const QueryFilter3D& filter = {}) const;
    std::optional<RayHit3D> sphere_cast(Vec3 from, Vec3 to, float radius, const QueryFilter3D& filter = {}) const;
    std::vector<Entity> overlap_box(Vec3 center, Vec3 size, Vec3 rotation, const QueryFilter3D& filter = {}) const;
    std::vector<Entity> overlap_sphere(Vec3 center, float radius, const QueryFilter3D& filter = {}) const;
    void debug_lines(const std::function<void(Vec3 from, Vec3 to, Color)>& line) const;
};
```

The same input must give the same result in every run on the same machine, with any number of threads. Replays depend on it.

### animation3d

```cpp
struct Animator {                        // next to a MeshRenderer with a skinned model
    std::string animation;               // name in the model; empty: rest pose
    float speed = 1;
    bool playing = true, loop = true;
    float blend_seconds = 0.2f;          // mix with what was shown before, when `animation` changes
    // Not saved.
    float time = 0;
};
struct AnimationFinished3D { Entity entity; std::string animation; };

class AnimationSystem3D {
public:
    AnimationSystem3D(Registry& registry, AssetManager& assets, JobSystem& jobs);
    void step(float dt);
    std::span<const AnimationFinished3D> finished() const;                  // animations without loop, last step
    // Matrices of all nodes of the entity's model, relative to the entity, between the last two steps.
    // Empty when the entity has no Animator or its model is not loaded. The renderer multiplies them with inverse_bind.
    std::span<const Mat4> node_matrices(Entity e, float alpha) const;
};
void register_animation3d_components(ComponentRegistry& components);
```

### render3d

`components.hpp` and `camera.hpp` exist. The renderer:

```cpp
struct RenderSettings3D { bool vsync = true; int shadow_size = 2048; float render_scale = 1; };
struct RenderStats3D { int draw_calls = 0, objects = 0, culled = 0, lights = 0; std::uint64_t triangles = 0; double gpu_ms = 0; };

// The second implementation of Renderer2D, in gpu_renderer_2d.hpp. `screen` can be null: nothing is shown then, and the
// picture has the size of `window`, or the virtual size.
Result<std::unique_ptr<Renderer2D>> create_gpu_renderer_2d(gpu::Device& device, gpu::SwapChain* screen,
                                                           const RendererConfig& config, const Window* window = nullptr);
class SceneRenderer3D {
public:
    SceneRenderer3D(gpu::Device& device, Renderer2D& target, AssetManager& assets, const AnimationSystem3D& animations);
    void draw(const Registry& registry, const View3D& view, float alpha);   // into the current target of `target`
    void debug_line(Vec3 from, Vec3 to, Color color);                       // drawn on top in the next draw
    const RenderStats3D& stats() const;
};
```

- Both implementations of `Renderer2D` share `BatchRenderer2D` of `render2d`: geometry, batches, fonts and text. An implementation only creates textures and draws triangles, so both draw the same picture.
- `native()` of the renderer is a `GpuRenderer2D*`, and `native()` of its textures a `GpuTexture2D*` with the `gpu::Texture`. The scene renderer and the editor's ImGui backend call `GpuRenderer2D::begin_foreign()`. It sends what waits, ends the render pass, and returns the command list, the texture and the area to draw into. After their own passes they only call the 2D renderer again.
- `Renderer2D::begin_frame` starts the GPU frame, `present` ends it. `World3D::draw` runs between them, after anything drawn before was flushed. The 3D picture is tone mapped into the target; 2D colours are not.
- The 3D picture is drawn with the pixels of the real window, not of the virtual resolution. `View3D::viewport` stays in screen units.
- `Renderer2D::read_pixels` includes the 3D picture, so `--screenshot` works.
- An asset that is not loaded yet is not drawn. A missing material shows as magenta.
- With `SDL_VIDEODRIVER=dummy` there is no swap chain; everything else works, for tests.
