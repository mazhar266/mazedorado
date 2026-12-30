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
| `script` | Lua API and script components | all above; with 3D also physics3d and animation3d, see [script](#script) | Lua, sol2 |
| `gpu` | graphics card: device, swap chain, buffers, textures, pipelines, shaders | core, platform | NRI, Slang (build only), SDL3 |
| `model` | glTF models, materials, images and simple shapes as data in memory | core, assets | cgltf, meshoptimizer, stb_image |
| `physics3d` | Jolt wrapper, character controller | core, ecs, assets, model | Jolt |
| `animation3d` | skeletal animation | core, ecs, assets, model | - |
| `render3d` | 3D components, camera, the 3D renderer, and the second implementation of `Renderer2D` | core, platform, ecs, assets, gpu, model, render2d | bc7enc |
| `runtime` | `Engine`, `project.json`, the `maze_player` program | all above | - |

[3D modules](#3d-modules) describes the modules from `gpu` to `render3d`. The CMake option `MAZE_ENABLE_3D` (default ON) builds them. With OFF, everything else builds and runs all 2D projects.

Third-party libraries other than nlohmann/json are linked privately: their headers do not appear in public headers.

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

Physics works in the world, in 2D and 3D:

- A body (with `RigidBody` or `RigidBody3D`) that is below a parent moves by itself. When the parent moves **by physics**, the body stays where it is in the world, and its `Transform` changes. When the **game** moves the parent, the body goes with it.
- A collider without a body goes with its parent, in the same step. In 3D it is part of the body above it, if there is one.
- After the step, parents are written before their children.

A 2D camera with `follow` compares places in the world. It does not follow something that is below itself.

## Frame order

`Engine::frame()`:

1. Read system events into `Input`; `Window` handles the keys for full screen.
2. `JobSystem::pump_main`, `AssetManager::update` (finishes loaded assets, hot reload).
3. Run 0 to 5 fixed steps (default 60 per second, `FixedTimestep`). Then the window follows `RuntimeState::fullscreen`, which scripts can change.
4. `AudioSystem::update`.
5. Draw: `render_scene` with interpolation, colliders if switched on, the overlay, then `present`. In 3D projects, wait if `Graphics3D::frame_limit` says so ([speed of the frames](#speed-of-the-frames)).

Before the first frame, `Engine::create` loads the start scene and waits for its assets. In a 3D project, `maze_player` then shows the name of the project and a bar as soon as that takes longer than half a second (`EngineConfig::loading_picture`), and the window answers the system: it can be moved, resized and closed. The bar is the share of finished assets of all that are known. It never goes back when an asset asks for others. No step, no script and no game time passes meanwhile. `Window::keep_alive` leaves all events in the queue, so the first frame gets them as without the picture. After closing, `frame()` returns false at once, and what has not begun to load is left out. The full bar stays until the first frame is drawn: only then the scene is made, its models go to the graphics card and most of its pipelines are created, all on the main thread, so the window does not answer in that short time. There is none with `--hidden`, `--fixed`, `--strict`, `--frames`, `--input` or `--benchmark`, in 2D projects and in the editor. The name is written with the font inside the program, which has only Latin letters: a name with others appears only in the title of the window.

One step in play mode:

1. `SceneManager::update`: switches the scene if a requested one is ready.
2. `Input::begin_step`.
3. `store_previous_transforms`.
4. Systems of phase `BeforeScripts`.
5. `ScriptSystem::update`: `on_start` of new scripts, events of the window (`"window:focus_lost"`, `"screen:resized"`), timers, `on_update`.
6. `Registry::flush_destroyed`.
7. Systems of phase `BeforePhysics`, then `PhysicsWorld::step`.
8. `ScriptSystem::dispatch_contacts`.
9. Systems of phase `AfterPhysics`.
10. `update_animations`, `ScriptSystem::dispatch_animations`.
11. `ScriptSystem::late_update`: `on_late_update`.
12. `update_cameras`. `AudioSystem::advance`, the time by which the loudness of voices is measured.
13. `Registry::flush_destroyed`.

In a 3D scene the same steps run, with these differences:

- Step 7: `World3D::step_physics` instead of `PhysicsWorld::step`.
- Step 8: `World3D::dispatch_contacts`.
- Step 10: after `update_animations` also `World3D::step_animations`; then `ScriptSystem::dispatch_animations` and `World3D::dispatch_animations`.
- Before step 12: `World3D::finish_step`. If a script has moved an entity whose feet or hands belong to places in the world, they are placed again.
- Step 12: no `update_cameras`. A 3D camera is moved by scripts or its parent.
- Drawing: `World3D::draw` first, then `render_scene` for the 2D elements on top, then the overlay.

While paused, steps 3, 4, 6 to 10, `finish_step` and 12 are skipped and time stands still, except that `flush_destroyed` always runs at step 13. In steps 5 and 11 only scripts with `runs_when_paused` run. In edit mode a step does only 1 and 2.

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
- `parallel_for` may be used to read components, or to write components of different entities, while no entity or component is added or removed. The caller works too, but runs no other jobs while it waits, as `wait` does: decoding a picture could stop the game for a moment.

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

A 3D project has version 2 and up to four more keys:

```json
{
  "version": 2,
  "dimension": "3d",
  "icon": "images/icon.png",
  "physics_3d": { "gravity": [0, -9.81, 0] },
  "graphics": { "quality": "medium", "shadow_distance": 60 }
}
```

`dimension` is `"2d"` or `"3d"` and required in version 2. `physics_3d` and `graphics` are only for 3D projects. The default of `physics_3d` is shown. `graphics` sets the quality of the 3D picture: `quality` (`low`, `medium`, `high`, the default, or `ultra`) gives the start values, and every other key replaces one. The keys are listed under [render3d](#render3d). `vsync` there and in `window` must both be true to wait for the screen. `icon` is a PNG file for the window and the task bar, best 256 x 256 pixels; without it, the window has the icon of the engine. A 2D project without an icon is saved as version 1.

`version`, `name`, `id` and `start_scene` are required. Defaults for the others: 1280 x 720 at scale 1, black, 60 steps, `assets.json`, no startup script, no gravity, full volume, no input. An unknown key is an error.

- `window.width` and `height` are the *virtual resolution*: the screen has this many screen units, whatever the size of the window. It is scaled to the real window, with bars when the shape differs.
- `window.fit` (version 2, 3D projects) says what happens in a window of another shape: `"bars"` (default) or `"expand"`. See [window shapes](#window-shapes).
- `id` names the folder for saved games. Changing it loses them.
- `startup_script` runs once before the first scene. Use it to fill `maze.state`.
- `window.fullscreen` starts the game in full screen: it fills the screen where the window is, without changing the resolution of the screen. See [full screen](#full-screen).
- Names for bindings are in [Bindings](#bindings).

#### Bindings

A binding is `key:<name>`, `mouse:<name>` or `pad:<name>`. An unknown name is an error.

| Device | Names |
|---|---|
| `key:` letters and digits | `a` to `z`, `0` to `9`. They mean the place on a US keyboard, so `w`, `a`, `s`, `d` lie together on every keyboard |
| `key:` arrows and paging | `left`, `right`, `up`, `down`, `home`, `end`, `pageup`, `pagedown`, `insert`, `delete` |
| `key:` others | `space`, `return` (the large Enter key), `escape`, `tab`, `backspace`, `f1` to `f12`, `left_shift`, `right_shift`, `left_ctrl`, `right_ctrl`, `left_alt`, `right_alt` |
| `key:` signs | `-`, `=`, `[`, `]`, `;`, `'`, `,`, `.`, `/` |
| `key:` number pad | `keypad_0` to `keypad_9`, `keypad_enter`, `keypad_+`, `keypad_-`, `keypad_*`, `keypad_/` |
| `mouse:` | `left`, `middle`, `right` |
| `pad:` buttons | `south`, `east`, `west`, `north` (A, B, X, Y on an Xbox gamepad; cross, circle, square, triangle on a PlayStation one), `back`, `start`, `left_shoulder`, `right_shoulder`, `left_stick`, `right_stick` (pressing the stick), `dpad_up`, `dpad_down`, `dpad_left`, `dpad_right` |
| `pad:` axes, -1 to 1 | `left_x`, `left_y`, `right_x`, `right_y`. Right and down are positive |
| `pad:` triggers, 0 to 1 | `left_trigger`, `right_trigger` |

Other keys have the names of [SDL scancodes](https://wiki.libsdl.org/SDL3/SDL_Scancode), in small letters and with `_` for a space. Used as an action, a pad axis counts as pressed above 0.5. `analog` of an axis takes only pad axes and triggers.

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
| `model` | glTF 2.0: `.glb`, `.gltf` | `scale`: number, default 1; `rotation`: three angles in degrees, default `[0, 0, 0]`; `simplify`: `false` makes no simpler meshes for the distance, default `true`; `events`: moments in animations, below |
| `material` | material JSON, below | |
| `image` | PNG, JPG; `.hdr` | `usage`: `"color"` (default, sRGB), `"data"` (linear), `"normal"`, `"hdr"`; `filter`: `"linear"` (default), `"nearest"`; `wrap`: `"repeat"` (default), `"clamp"`; `compress`: `false` keeps exactly these pixels on the graphics card, see [Pictures in memory](#pictures-in-memory) |

`model`, `material` and `image` are only for 3D projects. `texture` is for 2D elements, `image` for materials and the sky.

`events` of a model gives names to moments of its animations, for footsteps and hits. Times are seconds from the start of the animation and not after its end. Animations have the names of the model file:

```json
"options": { "events": { "walk": [ { "time": 0.2, "name": "step" }, { "time": 0.7, "name": "step" } ],
                         "attack": [ { "time": 0.3, "name": "hit" } ] } }
```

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

`list_field` describes a list of objects in the same way as a component, for example the `chains` of `SpringBones`. Its type is `Json`. Unknown keys, wrong types and values outside the limits are errors that name the component, the index and the key, and then nothing changes. A list has at most 256 entries (`kMaxListItems`). Such a field is only written when it is not the default, and in each object the first field and those that differ from their defaults. Fields with asset IDs are not possible in such lists.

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
  --draw-every <n>      draw only every n-th frame, 0: none; see below
  --draw-last <n>       draw only the last n frames; needs --frames
  --window <w>x<h>      size of the window, instead of the project's
  --fullscreen          fill the screen, instead of the project's setting
  --windowed            do not fill the screen
  --graphics <key>=<v>  a graphics setting that wins over the project and its scripts, such as
                        quality=low; can be repeated; only for 3D projects
  --benchmark <file>    measure 1000 frames, or --frames, and write the times as JSON
  --strict              stop with exit code 3 at the first script error
  --log <level>         trace, debug, info, warn, error
  --no-hot-reload
  --version
```

Without a project folder, `maze_player` runs the project in its own folder, or in the folder `game` beside it. If there is neither, it explains how to start a game, and the exit code is 2. So players can start a game with a double click: give them `maze_player` and the project as `game` beside it.

People who start a game with a double click see no terminal. So the reason why a game cannot start, and the loss of the graphics card, also appear in a message box, with the place of the log file. There is never a box with `--hidden`, `--strict` or `--frames`, or without a display, so that no test waits for a click. On Windows, the console window that a double click opens is closed.

Exit codes: 0 normal end, 1 the project could not be started, 2 wrong command line, 3 script errors with `--strict`, 4 the graphics card stopped working. An input file that cannot be read counts as a wrong command line.

An input file drives a game without a person, for tests. Frames count from 0:

```json
[
  { "frame": 10, "binding": "key:right", "value": 1 },
  { "frame": 70, "binding": "key:right", "value": 0 },
  { "frame": 80, "mouse": [100, 50] },
  { "frame": 90, "binding": "mouse:motion_x", "value": 25 }
]
```

`mouse:motion_x` and `mouse:motion_y` move the mouse by a number of counts, as `maze.input.mouse_motion` gives them. They can be used only here, not for actions and axes.

With `--fixed`, each step first waits until everything that was requested is loaded, so a scene switch always happens in the step after `maze.scene.load` and a replay gives the same result in every run.

`--draw-every 0` runs a game without drawing, for long tests of 3D games on computers without a fast graphics card. Steps, input, scripts, physics, sound, loading and scene changes are the same as with drawing, with `--fixed` also bit for bit: a frame that is not drawn still asks for the assets it would show. `--screenshot` always draws the last frame. In 3D it can look a little rougher than in a run that draws every frame, because temporal anti-aliasing has no earlier frames to mix. `--draw-last 12` instead of it draws the last twelve frames, and the screenshot is as calm as in the game: use it to judge a picture. Not together with `--benchmark`. The replays of 3D projects in `tests/smoke` use `--draw-every 0`.

**Pictures and memory with `--hidden`.** Without a window, pictures are not compressed and nothing is stored, so that no run depends on the one before it. All tests and replays work like that. They look a little better than for a player, and need about four times the memory. To see and measure what a player gets, set the environment variable `MAZE_TEXTURE_CACHE=<folder>`: pictures are then compressed, and stored in that folder. The first run with a new folder is slow; measure the second one. See [Pictures in memory](#pictures-in-memory).

Without a display, set `SDL_VIDEODRIVER=dummy` and `SDL_AUDIODRIVER=dummy`. The log also goes to `log.txt` in the preference folder. Its first line names the version of the engine, the kind of build and the system.

### Window shapes

`"window": { "width": 1280, "height": 720, "fit": "expand" }` in a 3D project lets the picture fill every window, without black bars. The scale is the same as with bars, so 1280 x 720 units always fit into the window. What is left over on the longer side becomes more screen units there:

| Window | Screen in units with `"expand"` |
|---|---|
| 1920 x 1080 (16:9) | 1280 x 720 |
| 1920 x 1200 (16:10) | 1280 x 800 |
| 2560 x 1080 (21:9) | 1707 x 720 |
| 1024 x 768 (4:3) | 1280 x 960 |

- **3D picture**: `fov` of a `Camera3D`, or `height` of an orthographic one, is for the height in the project. A wider window shows more at the sides, a higher one more above and below. So everybody sees at least what the project's own shape shows. In a very high and narrow window the angle stops at 170 degrees.
- **Screen elements** are placed for the size in the project. Their field [`anchor`](components.md#anchor) says with which edge they move when the screen is larger. Scripts ask for the size with `maze.camera.screen_size()` and hear of changes with the event [`"screen:resized"`](lua-api.md#mazeevents).
- **2D scenes** of the project show more of the world on the longer side.
- Mouse positions, `to_screen` and `to_ray` use the larger screen: 0, 0 is always the top left corner of the window.
- The size of the window must not change the rules of the game, or a replay with `--input` would give another result. Mouse *positions* in an input file are screen units, so play such a file with the shape of window it was made for. `mouse:motion_x` and keys do not depend on it.
- The editor always plays with the size in the project, and its camera preview has that shape too. To try others, start `maze_player` with `--window 1720x720`.

In C++ this is `ScreenFit` in `RendererConfig`; `Renderer2D::virtual_size` is the size now.

### Full screen

Alt+Enter and F11 switch full screen in every game, and scripts can do it with [`maze.window`](lua-api.md#mazewindow). Leaving full screen gives the window its old size and place. A key that the project uses stays with the project:

- F11 does nothing by itself when an action or axis has `key:f11`.
- Alt+Enter does nothing by itself when an action or axis has that Alt key (`key:left_alt` or `key:right_alt`).
- Otherwise the game does not see the Enter of an Alt+Enter, so it does not start something in a menu.

These keys work only on a real keyboard: a replay with `--input` never switches. The editor and hidden windows never change; there `maze.window.fullscreen()` only tells what a script has set.

### Speed of the frames

With vsync, showing the picture waits for the screen. When there is nothing to wait for, a 3D game waits by itself, so that the graphics card does not work for nothing: a minimised or covered window gets 60 frames per second, and without vsync a game gets as many as the screen can show. With `--fixed` and `--benchmark` there is no limit. The steps of the game are the same in all cases.

### Benchmark

`--benchmark <file>` runs as many frames as it can, without vsync. It switches `--fixed` on, so every run of the same scene has the same work: one step per frame. The first 60 frames, but at most half of all, are not measured. Use a release build. To measure one size on every computer, draw without a window:

```bash
maze_player my-game --hidden --window 1920x1080 --benchmark result.json
```

All times are in milliseconds, with `average`, `median`, `p95`, `p99` and `max`: 95 of 100 frames took at most the time in `p95`.

| Key | Contents |
|---|---|
| `adapter`, `backend`, `software`, `video_memory_mb` | the graphics card. In 2D projects only the name of SDL's renderer |
| `resolution`, `frames`, `build`, `system`, `project`, `scene`, `engine`, `processor_threads` | what was measured, and where |
| `frame_ms`, `frames_per_second` | whole frames, by the clock |
| `cpu_ms` | parts of the frame on the main thread, as in the profiler. `draw/wait for graphics card` is long when the graphics card is the slower one |
| `gpu_timing` | `true` if the times of the graphics card could be measured. `false` in 2D projects and when the card or its driver has no timers, as on virtual Macs; the log says why |
| `gpu_ms` | passes on the graphics card. `frame` is all of them. Empty when `gpu_timing` is `false` |
| `gpu_recording_ms` | how long the main thread needed to describe these passes |

A name such as `frame/3D/bloom` is a part of `frame/3D`. The file has no names of folders or users.

**Mesa's software driver (`"software": true`, llvmpipe) does not measure compute passes.** Fog, reflections, ambient occlusion, bounced light, contact shadows, depth of field, motion blur and automatic exposure appear with about 0 ms there, although they take time: it is part of `frame/3D`, but of none of the passes in it. So never conclude from such a file that an effect is free. To learn what an effect costs there, measure with and without it, by turns, and compare the processor time of the program rather than `frame_ms`, because other programs share the same processor. Graphics cards measure these passes like all others.

## 3D modules

Everything here is in the namespace `maze`, main thread only unless noted.

Decoding and GPU upload are separate: `model` gives plain data, which `physics3d`, `animation3d` and tests can use without a graphics card. `render3d` uploads an asset when it first draws it, and again when `AssetHandle::version` changes.

### gpu

The only module that knows a graphics API, through the library NRI. Everything else uses `gpu::Device` and the plain descriptions in `types.hpp`. The headers are the reference; this is what they build on.

- **Backends.** Vulkan 1.2 or newer on Linux, Direct3D 12 on Windows with Vulkan as fallback, and Vulkan through MoltenVK on macOS. `Capabilities` says what the card can do. Mesh shaders, ray tracing, bindless textures and others are optional: ask first, and have another way.
- **Handles.** `Buffer`, `Texture`, `Pipeline` and so on are small values with a generation. A handle that was destroyed is recognised: the call is logged and skipped. `destroy` may be called at any time; the memory is freed when the card is done with it.
- **Frames.** `begin_frame` waits until the card is at most `frames_in_flight` (2) behind and gives the `CommandList`. `end_frame` submits and shows. In a 3D project `Renderer2D` calls both, see [render3d](#render3d).
- **Uploads.** `create_*`, `update_buffer` and `update_texture` copy the data at once. The card copies it before all other work of the frame. Data for one frame only goes into `transient` memory.
- **States.** Each resource is in one `State`; `transition` names the new one. The render graph of `render3d` does it for the passes of the 3D scene.
- **Binding.** `space0` has the push constants, `space1` and up are bind groups. Groups and push constants stay valid until a pipeline with another layout is set, or until graphics changes to compute or back.
- **Clip space** has y up, reversed depth from 1 to 0, and front faces are counter-clockwise, on every backend.
- **Threads.** Main thread only.

**Shaders** are written in Slang and compiled while the engine is built; a game has no shader compiler. `maze_add_shaders(<target> <file.slang> ENTRIES <function>:<stage>...)` in `cmake/MazeShaders.cmake` embeds SPIR-V, and DXIL on Windows, and makes the header `shaders/<file>.hpp`.

A shader that works with one driver may fail with another. Four rules, each from a real fault:

- **A position is the same in every pass.** Drivers may round two shaders differently, and then a surface fails the depth test against itself. Slang drops `precise`, so the engine marks the position of every vertex shader as invariant for Vulkan (`src/spirv.cpp`), and the build compiles them strictly for Direct3D.
- **A vertex shader names only the attributes that its pipeline has**, used or not. Vulkan forgives it, Direct3D refuses the pipeline.
- **No type of Metal as a name**: `half`, `char`, `short`, `long` and their unsigned kinds. CMake stops at them.
- **Random patterns come from whole numbers**, never from `frac(sin(x) * 43758)`: the sine of a large number is another one on every card.

**The window.** `SwapChain` follows the size of its window. `acquire` gives no texture when there is nothing to draw on, such as a minimised window. That is not an error.

**Errors.** `Device::create` fails with a message when there is no usable driver. A software driver is accepted, with a warning in the log. When the card is lost, because its driver crashed or was replaced, or when the driver refuses a command list, `end_frame` returns an error and `lost()` is true from then on. The reason is in the log once. Later commands do nothing, and `create_*` fails. There is no way back for this device.

**Timing.** `set_timing` measures every part between `begin_label` and `end_label` on the card; `timings` gives the newest finished frame without waiting. Labels also show up in RenderDoc and similar programs.

**For developers**, environment variables of `maze_player` and the editor in 3D projects:

| Variable | Meaning |
|---|---|
| `MAZE_GPU_VALIDATION=1` | checks every call; mistakes are in the log, and the program ends with an error in the log if there was one. On Linux, install `vulkan-validationlayers`; on Windows, the optional feature "Graphics Tools" |
| `MAZE_GPU_BACKEND=vulkan` or `d3d12` | instead of the usual one |
| `MAZE_GPU_ADAPTER=<text>` | uses the card with this text in its name |
| `MAZE_TEXTURE_CACHE=<folder>` | compressed pictures go there, see [Pictures in memory](#pictures-in-memory). Also without a window, where nothing is compressed otherwise: for pictures and measurements that are like those of a player |
| `MAZE_GPU_TESTS=require` | tests fail without a device, instead of being skipped |

Tests that need a card have the CTest label `gpu` and print `gpu tests: device <name>` or `gpu tests: skipped, <reason>`. On Linux they run without a card on Mesa's software driver.

### Models

glTF 2.0, as `.glb` or `.gltf` with its `.bin` and pictures next to it (read with `AssetSource::read_relative`, so they are watched too). `maze_model_info <file>` lists what the engine reads from a file, with the names of nodes and animations.

- Read: triangles, strips and fans with positions, normals, tangents, two UV sets, vertex colours, joints and weights; nodes; skins; animations (step, linear, cubic); metallic-roughness materials with PNG and JPG pictures; `KHR_materials_emissive_strength`, `KHR_texture_transform`, `KHR_mesh_quantization`, `EXT_meshopt_compression`, `KHR_meshopt_compression`, `EXT_mesh_gpu_instancing`.
- `EXT_mesh_gpu_instancing` draws one mesh at many places, from lists of `TRANSLATION`, `ROTATION` and `SCALE`: a meadow with thousands of tufts is one model on one entity. Each place is culled, dissolved and simplified by itself. Colliders use the mesh once.
- Ignored with one warning per model: cameras, lights, morph targets, points and lines, other optional extensions. An extension under `extensionsRequired` that is not read is an error.
- Only the scene that the file shows first is read, and the joints that its skins need.
- Missing normals are flat. Missing tangents are made with the method of MikkTSpace, from the UV set of the normal map. Eight joints per vertex are read, and the four strongest are kept.
- Each part is sorted for the vertex cache and gets up to 8 levels of detail, each with about half of the triangles of the one before. The option `simplify` switches them off: blades of grass and cards with leaves only get worse, use `lod_models` for them. A level in which a triangle would turn over is made in another size, or left out with all after it. `MeshLod::error` is in the units of the positions: multiply it with the scale of the node and of the entity to get metres.
- A material has one UV transform for all of its pictures. If they differ in the file, that of the first picture counts, with a warning.
- A negative scale of a node keeps its sign; the renderer turns the front side round. A mesh with a skin is placed by its joints alone: the transform of its own node does not count, as glTF says.
- A broken file is an error, never a crash. A small file that would need very much memory, because it names the same data thousands of times or claims to have billions of vertices, is refused.

The same file gives the same data, bit for bit, on any number of threads.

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
  "uv_offset": [0, 0],
  "uv_rotation": 0
}
```

Only `version` is required; the values above, without the images, are the defaults. The meaning is that of glTF. Colours are sRGB from 0 to 255. Images are asset IDs of type `image`: base colour and emissive need the usage `color`, normal maps `normal`, the others `data`; another usage is an error. `uv_rotation` is in degrees, counter-clockwise, after the scale and before the offset. `metallic_roughness_image` has roughness in green and metallic in blue, `occlusion_image` uses red. `metallic`, `roughness`, `occlusion_strength` and `alpha_cutoff` go from 0 to 1, `normal_scale` and `emissive_strength` are at least 0. `alpha_mode` is `opaque`, `mask`, `blend` or `hashed`. `hashed` turns the opacity into fine noise that temporal anti-aliasing smooths into soft edges: for hair, eyelashes and fringes. It casts shadows and needs no sorting.

These keys are not part of glTF, and only come from material files. All of them can be left out:

| Key | Default | Meaning |
|---|---|---|
| `kind` | `"standard"` | or `"skin"`, `"hair"`, `"eye"`, `"cloth"`, `"foliage"`, `"ground"`, see below |
| `translucency`, `translucency_image` | 0 | light that comes through from behind, 0 to 1: ears, leaves, thin cloth. For hair 0 is a thick head of hair, which stays dark before the sun, 0.1 to 0.3 gives it a bright edge, and 1 is a single strand. Red of the image (`data`) multiplies it |
| `scatter_color` | white; skin: `[255, 80, 45]` | colour of the light that goes through the material. For hair, the tint of the second highlight |
| `clear_coat`, `clear_coat_roughness` | 0, 0.05 | a clear layer on top: varnish, wet lips |
| `detail_normal_image`, `detail_normal_scale` | 1 | a finer normal map on top of the other: pores, threads |
| `detail_image` | | a finer picture (`color`) that darkens and lightens; middle grey, 128, changes nothing |
| `detail_uv_scale` | `[8, 8]` | for both, multiplied with the UVs of the material |
| `height_image`, `height_scale` | 0 | red of the image (`data`), 1 is high, and its depth in metres: parallax with parts that hide each other, up to 18 metres away. A ground takes the height from its packed pictures instead, and its parts do not hide each other |
| `porosity` | from the roughness | 0 to 1: how much darker it gets when it is [wet](components.md#weather) |
| `puddles` | 0 | 0 to 1: how much of the puddles of the weather it can hold |
| `wind` | `"none"` | or `"grass"`, `"tree"`, `"cloth"`: how the [wind](components.md#weather) moves the vertices |
| `wind_strength` | 1 | |
| `wind_height` | 1 | metres from the fixed end of the plant to its tip; negative for what hangs down from its origin, such as cloth on a line |
| `wind_data` | `"height"` | what says how free a vertex is: `"height"`: y / `wind_height`; `"alpha"`: the alpha of the vertex colour, 0 is fixed; `"color"`: red sways, green flutters, blue is a phase of its own. Alpha is then no opacity, and `"color"` no tint |

- **skin**: `scatter` (1, from 0 to 1) is how far light goes around the edge of the shadow, red furthest. The radius of the surface decides as well, so a nose is softer than a cheek. It has two highlights. The mesh needs smooth normals.
- **hair**: strands run along v of the picture, from the root to the tip, or along u with `"strand_direction": "u"`. `strand_shift` (-1 to 1) moves the highlight. Cards look best with normals that point away from the head.
- **eye**: one mesh for the ball. The iris lies `iris_depth` (0.35 of its radius) below a clear, wet layer. `iris_center` (`[0.5, 0.5]`) and `iris_radius` (0.12) say where it is in the picture, in UV units; two eyes share one material when they share their UVs. `iris_rim` (0.6) darkens its border, and `pupil` (1, from 0.5 to 2) is the size of the pupil relative to the picture.
- **cloth**: `sheen_color` (black) and `sheen_roughness` (0.5) are the soft light of small fibres at the edges.
- **foliage**: `normal_up` (0 to 1) turns the normals to the sky, so that a field of grass is lit like the ground below. Holes of `mask` keep their size in the distance and get soft edges; in the other kinds they stay as in glTF.
- **ground**: up to four `layers`, each with `image`, `normal_image`, `packed_image` (`data`; red: occlusion, green: roughness, blue: height), `uv_scale`, `color`, `roughness` and `normal_scale`. `mask_image` (`data`, over the UVs) or, with `"layer_weights": "color"`, the vertex colour says where each one is: red, green and blue are the layers 2, 3 and 4, the first one takes the rest, and alpha multiplies `puddles`. Where layers meet, the higher one wins, with a border as sharp as `layer_sharpness` (0.7). `layer_variation` (0.5) mixes in a much larger copy in the distance, against visible tiles. A ground is always opaque.

Wind moves the picture only. `"tree"` lets the whole tree sway by the height, and the parts that are free swing and flutter; set `wind_height` to its height. `"cloth"` hangs into the wind and has folds; it is never simplified in the distance, and needs a vertex every 5 to 10 cm. Meshes with a skin do not move in the wind.

### model

The headers are `maze/model/model.hpp` and `shapes.hpp`. What they do not say at one glance:

- Loaded data never changes. A reload makes a new object, so whoever keeps data that was calculated from a model also keeps `AssetHandle::share()` and compares it.
- `ImageRef::get` gives the picture, from a model or from a material file, or nothing while it is loading. A material keeps its images loaded. When an image is loaded again, `ImageRef::handle.version()` rises, not the version of the material.
- `transform_uv` is what a shader has to do with the UVs, `ImageRef::uv_set` says which of the two sets a picture uses.
- `MeshPart::joint_bounds` is for the box around an animated part: the sum of `transform(node matrix * inverse_bind, box)` over the joints.
- `parse_model`, `parse_material` and `decode_image_data` need no `AssetManager` and work on any thread. `shape_mesh` also.
- `register_model_assets(assets, prepare)` calls `prepare` for every decoded picture, also for those inside of models, while the asset loads. It runs on several workers at once, so it must be thread safe. An error or an exception in it makes the asset fail. It can fill `ImageData::prepared`; `pixels` always stay, for users without a graphics card. Because the asset is ready only afterwards, a scene does not start before its pictures are prepared.

### physics3d

Done. `components.hpp` has `RigidBody3D`, `Collider3D` and `CharacterController3D` ([fields](components.md#rigidbody3d)), `physics_world.hpp` the class `PhysicsWorld3D`: `step`, `contacts`, impulses and forces, gravity, queries, and `debug_lines`. Both have the details in comments. Compared with the draft, `CharacterController3D` got `mass` and `push_force`, because a character stands on things and pushes them.

- **Bodies.** The colliders of a body are its own and all below it, up to the next `RigidBody3D`. They become one body in Jolt with several shapes. Each keeps its own layer, friction, restitution and contacts. A body needs at least one collider. If all of them are sensors, their density gives the mass.
- **Changes by the game** are applied at the start of the next step: another form, layer, type, mass or scale makes a new body with the same velocity, and does not end contacts that go on. A `Transform` that differs from what the last step wrote is a teleport. This is also true for a kinematic body, so a platform that carries characters must move with its `velocity`.
- **Sensors** are not part of the simulation. After each step the module looks for what is inside each of them, so they also find sleeping and static things. With `continuous`, everything on the way counts. A `mesh` as a sensor uses its convex hull, because a mesh has no inside.
- **Sleeping.** Jolt reports that contacts end when a body falls asleep. The module hides that: for a game, nothing changed.
- **Characters** move before the bodies in each step. They are not bodies but cast their capsule through the world. Inside each is a kinematic body, so that things bump into it and queries and sensors find it. Characters block each other and do not push each other.
- **Models.** `convex` and `mesh` read `ModelData` of the module `model` in the rest pose, with skins. Only `model_geometry.cpp` knows that module. A collider appears when its model is loaded and changes with hot reload.
- **Limits.** Positions are at most 40 km from the origin, colliders 20 km in size, speeds 5000 metres and 10000 degrees per second. There can be 65536 bodies, and as many places where two of them touch. Bad values are limited or replaced, with one warning for each entity.

**The same input gives the same result** in every run and with any number of threads. Contacts are sorted by entity: ends first, then begins. When a world has no bodies left, it starts again from nothing, so a scene does not depend on the one before it.

Jolt is built with `CROSS_PLATFORM_DETERMINISTIC`, so results are meant to be equal between compilers and systems too, and recorded games can be replayed anywhere. It forbids fused multiply-add, and angles are worked out with Jolt's functions, not those of the C library. A test compares a hash of 600 steps with a fixed number. Two things outside the module can still make a difference: functions such as `math.sin` in Lua, and, on ARM, fused multiply-add in the matrix functions of `core` for bodies with a parent.

### animation3d

The headers are `maze/animation3d/components.hpp` (`Animator`, `NodeAttachment`), `motion.hpp` (all other components) and `animation_system.hpp`; the fields are in [components.md](components.md#animator).

```cpp
AnimationSystem3D(Registry& registry, AssetManager& assets, JobSystem& jobs, ModelOf model_of);
void set_surroundings(AnimationSurroundings surroundings);            // ground, wind, voices
void step(float dt);
void finish_step();                                                   // after the last scripts of the step
std::span<const AnimationFinished3D> finished() const;                // entity and name, last step
std::span<const AnimationEvent3D> events() const;                     // entity, animation and name, last step
bool restart(Entity e, AnimationLayer3D layer = AnimationLayer3D::Body);
std::optional<Pose> node_world_pose(Entity e, std::string_view node) const;
bool has_node(Entity e, std::string_view node) const;
std::optional<float> animation_length(Entity e, std::string_view animation) const;
std::optional<AnimationSpeed3D> animation_speed(Entity e, std::string_view animation) const;
std::vector<std::string> animation_names(Entity e) const;
std::span<const Mat4> node_matrices(Entity e, float alpha) const;     // relative to the entity
void prepare_matrices(float alpha);                                   // optional, before drawing
```

`model_of` gives the model of an entity, and how far it is moved from the entity. This module cannot see `MeshRenderer`, because `render3d` uses it and not the other way round. The runtime connects them:

```cpp
[](const Registry& r, Entity e) {
    const auto* m = r.try_get<MeshRenderer>(e);
    return m ? AnimationSystem3D::ShownModel(m->model, m->offset) : AnimationSystem3D::ShownModel();
}
```

`set_surroundings` connects what else is outside of this module, each as a function that may be missing: the ground below feet (`physics3d`; people and the own body do not count), whether a body stands on something and how fast it walks (`CharacterController3D`), the wind (`render3d`), and the loudness of a voice (`audio`). Ground and wind are asked from several threads at once during a step and only read.

How a pose is made, for each entity with an `Animator`:

0. **Movement**, with `Locomotion`: a mix of animations for the speed and direction, or standing, or turning. It takes the place of the rest pose below.
1. **Body**: `animation`, or a mix of it with `blend_with` at the place `blend`. All animations of a mix run in step: they are at the same part of their cycle, and a cycle takes as long as the mix of their lengths. A single pose has no length and does not slow the others down. Nodes that an animation does not move are in the rest pose.
2. **Overlay**: `overlay`, for `overlay_node` and everything below it. Nodes that it does not move keep the pose of the body.
3. Both parts change slowly. When the name or the list changes, the new animation starts at weight 0 and has full weight after `blend_seconds`; the old one goes on until then. A change can interrupt a change without a jump. Up to four are mixed; with more, the oldest two become a fixed pose. `overlay` begins and ends in the same way. Changing `blend` acts at once: scripts move it gradually.
4. **Layers** of `AnimationLayers` that replace, one after the other.
5. With `Animator::inertial` nothing is mixed in time: the new animation is played alone, and the difference to the old movement, place and speed, gets smaller on a curve with the smallest jerk. This costs one animation instead of two and has no jump, also when changes interrupt each other.
6. **Additive layers.**
7. The parts of `motion.hpp`, in this order, because each one builds on those before it: `FootIK` (pelvis and legs), `Aim` (measured without additive layers), `LookAt`, `HandIK`, `Face`, `SpringBones`.

Rules:

- The step that notices a new animation shows its first moment; time runs from the next step on. This is as in 2D.
- `time` and `overlay_time` are not saved. C++ can set them to jump to a place, and to 0 to play the same animation again. When only `blend_with` changes, `time` goes on.
- An animation without `loop` stays at its last pose and is in `finished` once; the overlay too. The order is that of the entity indices, the body before the overlay.
- `node_matrices` always fits the model that the `AssetManager` has at that moment. After a reload, names are looked up again, a slow change ends at once, and `time` is kept.
- A name that the model does not have gives one warning and shows the rest pose, or for an overlay the body.
- Quaternions are mixed on the shorter way.
- The result does not depend on the number of threads. Only the poses are calculated on other threads.

**Events** are named moments of an animation, such as a step or a hit. They come from the option `events` of the model in the [manifest](#asset-manifest), and `events()` lists those of the last step.

- Each event comes once in each pass, whatever the speed or the length of the steps are; a step over several passes gives all of them (at most 100 passes). One at time 0 comes with the first moment, one at the very end together with `finished`: hand out `events()` first, then `finished()`.
- In a mix, only the animation with the larger part speaks. When this changes in the middle of a pass, events with the same name are matched in their order: the second `step` of the walk is the second `step` of the run, and comes once.
- An animation that is being replaced gives no more events.
- After a jump to another place, a new pass begins there. A reload does not repeat events.

**Attachments**: `NodeAttachment` holds an entity at a node of its parent's model. At the end of `step`, after all poses of step 10, the system writes the entity's `Transform`, relative to the parent. This place in the frame order gives:

- Everything that reads transforms works as usual: children, drawing between steps, `world_pose`. `on_late_update` sees the new place and can still move the parent.
- Physics takes the place over at the start of its next step (step 7), like every change by the game. Contacts and queries after that step are right for what was drawn before it.
- Between steps, the entity is mixed from its own two places, and the model from its joints. For a joint that turns very fast (20 degrees in one step), both differ by about 1.5 percent of its distance from the axis in the middle of a step, and by nothing at the steps.
- An entity that is attached appears at the node at once, without a slide.
- The scale of the node is left out. Without an `Animator`, the rest pose counts.
- A collider without a body of its own is part of the body of its parent, if that has one: give a weapon a kinematic `RigidBody3D` then. A dynamic body cannot be attached; its place would be overwritten.

**Parts on top of the animations** (steps 0 and 4 to 7):

- What a component names is looked up when the component or the model changes. What depends on the registry, such as the place of a target, is read on the main thread before the poses are calculated; the rest runs on all threads. The state of springs and feet belongs to the step: `finish_step` begins again from the state before it.
- **FootIK.** A foot stands when it is low in the animation and slow in the world compared with the body. Then the point that carries it, heel or toes, stays where it was in the world: its distance from the animation is changed by exactly the way that the animation makes. In the air this distance gets smaller. Two rays below heel and toes give height and slope, a third one looks ahead for steps. The pelvis is as low as the longest leg needs it, after its heel has gone up; it never falls faster than 2.2 metres per second. A foot that has left the ground and is still behind the body does not hold it back: that foot goes up itself. Legs are never stretched. How steep the way is, measured over 0.8 metres, goes to `Locomotion`, which makes the steps shorter: in the pose they are scaled about the place below each hip.
- **LookAt and Aim** work with yaw and pitch in the model. Every joint first turns about the vertical axis and then about the one across, so the angles of the chain add up, whatever axes the joints have.
- **Animations of other models** (`animations_from`) are not copied. For each joint of the other model there is a rule that turns its pose into one of this model, so a library exists once in memory, however many models use it.
- **Locomotion** measures each animation once: feet that are low and move backwards give speed and direction, and the middle of the time that a foot stands gives the phase. Weights between animations come from gradient bands in speed and direction. Somebody who turns round twice within a moment is not shown walking to and fro: then his movement over almost a second counts.
- **Changes of an animation** (`inertial`, and always in `Locomotion`) begin with the pose and the speed of the old movement. That speed carries a joint on by 16 degrees at most. When changes interrupt each other all the time, what is left of the old ones is pulled to the new pose, more with every change, so no script can carry a body away from its animations. Meanwhile knees bend only to the side of the rest pose.
- **SpringBones** are points in the world that are moved by position (Verlet, at least 90 steps per second), so nothing explodes. An entity that jumps by more than 1.5 metres in one step takes them along.
- **Face**: blinks and movements of the eyes come from random numbers that depend only on the index of the entity.
- **Detail.** After the bodies are prepared, the main thread sorts them by the distance from the camera and gives each one its parts: the table is in [components.md](components.md#many-people). The camera is that of the game, not of the drawing, so `--draw-every 0` gives the same states.
- The same steps give the same poses, with any number of threads. Rotations use the functions for sine and square root of the C library, as in the rest of the engine.

Not done yet: root motion, compressed animations.

### script

`script` builds without the 3D modules. Only `src/api_3d.cpp` uses them, privately; `cmake/MazeScript3D.cmake` adds the libraries when `MAZE_ENABLE_3D` is on. Without it the same functions exist and fail, and no scene can be 3D then.

- `SceneManager::dimension` decides in each call whether a function of the Lua API means 2D or 3D. Places, turning and parents need only `core` and `ecs`.
- `ScriptServices` has `physics_3d` and `animations_3d`, both null in 2D projects. `World3D` hands them over, and calls `dispatch_contacts_3d` and `dispatch_animations_3d`, the latter with events before ends.
- `maze.graphics` works through two functions in `ScriptServices`, which the runtime connects to `World3D`. They are empty in 2D projects.
- Sounds with a place need `AudioSystem::set_listener`, which the runtime calls after each step with the place and the right side of `RuntimeState::view_3d`.
- `entity:destroy` runs `on_destroy` from the top down, each script after that of its parent, and then queues all of them. A child that got another parent meanwhile stays.
- The pointer is captured by `Input::capture_mouse`; `Window::poll_events` applies it. `Input::clear` ends it, so it ends when the window loses focus and when a game in the editor stops.

### render3d

```cpp
// The second implementation of Renderer2D, in gpu_renderer_2d.hpp. `screen` can be null: nothing is shown then, and the
// picture has the size of `window`, or the virtual size.
Result<std::unique_ptr<Renderer2D>> create_gpu_renderer_2d(gpu::Device& device, gpu::SwapChain* screen,
                                                           const RendererConfig& config, const Window* window = nullptr);
class SceneRenderer3D {                       // scene_renderer.hpp
public:
    using NodeMatrices = std::function<std::span<const Mat4>(Entity, float alpha)>;   // AnimationSystem3D::node_matrices
    static Result<std::unique_ptr<SceneRenderer3D>> create(gpu::Device&, AssetManager&, JobSystem&, NodeMatrices,
                                                           const RenderSettings3D& settings = {});
    void set_settings(const RenderSettings3D& settings);
    void draw(const Registry& registry, const View3D& view, float alpha, Renderer2D& target);          // its current target
    void draw(const Registry& registry, const View3D& view, float alpha, const SceneTarget3D& target); // any texture
    void step(const Registry& registry, float dt);      // moves the particles; in each step, last, not while paused
    void debug_line(Vec3 from, Vec3 to, Color color);   // drawn on top in the next draw
    void reset_history();                               // after a jump of the camera
    void reset();                                       // for a new scene: also without particles
    const RenderStats3D& stats() const;
};
Result<RenderSettings3D> parse_render_settings_3d(const Json& json);
```

- Both implementations of `Renderer2D` share `BatchRenderer2D` of `render2d`: geometry, batches, fonts and text. An implementation only creates textures and draws triangles, so both draw the same picture.
- `native()` of the renderer is a `GpuRenderer2D*`, and `native()` of its textures a `GpuTexture2D*` with the `gpu::Texture`. The scene renderer and the editor's ImGui backend call `GpuRenderer2D::begin_foreign()`. It sends what waits, ends the render pass, and returns the command list, the texture and the area to draw into. After their own passes they only call the 2D renderer again.
- `Renderer2D::begin_frame` starts the GPU frame, `present` ends it. `World3D::draw` runs between them, after anything drawn before was flushed. The 3D picture is tone mapped into the target; 2D colours are not.
- The 3D picture is drawn with the pixels of the real window, not of the virtual resolution. `View3D::viewport` stays in screen units.
- `Renderer2D::read_pixels` includes the 3D picture, so `--screenshot` works.
- `textures.hpp` prepares pictures while they load and takes them to the graphics card, see [Pictures in memory](#pictures-in-memory).
- In the first frame of a scene the renderer uploads everything it needs. After that at most about 24 MB per frame; what does not fit is drawn one or more frames later.
- An asset that is not loaded yet is not drawn. A missing material, picture of a base colour or sky shows as magenta, a missing model as a magenta box. The renderer uploads what it draws, and frees it when the `AssetManager` drops or replaces the object.
- 2D and 3D go into one picture in memory, 8 bits per channel, with the size of the window. `present` copies it to the window. So `--screenshot`, `--hidden` and a minimised window need no special case. 2D colours are mixed as they are stored, in sRGB, as `SDL_Renderer` does it.
- With `--hidden` or `SDL_VIDEODRIVER=dummy` there is no swap chain; everything else works, for tests.
- When the window changes its size, the next frame has the new one. While it is minimised, the game goes on and draws in the last size, but nothing is shown.
- When the graphics card is lost, `graphics_working` in `runtime/systems3d.hpp` is false. `maze_player` then ends with exit code 4, and the reason is in the log. A game that saves as it goes loses nothing.

#### Pictures in memory

What happens to a picture of the type `image`, or inside of a model, from the file to the card:

1. A worker thread decodes it, makes the smaller levels, and compresses them to a quarter of the size: colours and `data` to BC7, normal maps to BC5. In `data` pictures all four channels count the same, because each means something else.
2. On the main thread, when the asset is finished, `make_texture_uploader` puts it on the card and frees it in main memory. Only the levels up to 128 pixels stay, for the lists of the editor.
3. The textures belong to the device. All `SceneRenderer3D` that use it share them, and each ends with its `ImageData`: after a reload, or when the `AssetManager` drops it.

- **The cache.** Compressing takes about a quarter of a second of one processor core for each million pixels of a colour, and up to three times as long for `data`, so the first start of a game is slower. The results are kept in the user's cache folder (`mazedorado/textures`, at most 2 GB, the least used ones are deleted). The name of a file comes from the pixels, so nothing can be out of date. Damaged files are ignored.
- **Not compressed** are pictures with sides that are not multiples of 4 or with fewer than 256 x 256 pixels, those with the filter `nearest` or `"compress": false`, and the usage `hdr`. Use `"compress": false` for `data` where single pixels matter. A mask with sharp corners in several channels can be wrong by a tenth at such a corner.
- **Without a window** there is no cache and no compression, so that tests are independent of the computer. Pictures then need four times the memory. `MAZE_TEXTURE_CACHE=<folder>` switches both on.
- **Without the `ImageFinish`**, as in programs that only read assets, pictures stay in main memory, and a renderer uploads what it draws.
- `RenderStats3D::texture_memory` and `mesh_memory` say how much there is on the card.
- Memory that carried the data to the card is given back 60 frames after the last use.

#### How a 3D picture is made

`scene_extract.cpp` turns the registry into lists: places between two steps, boxes, level of detail, lights, and what each view (camera, each shadow map) sees. This runs on all threads. Equal parts with equal materials become one draw call. Then `scene_renderer.cpp` adds these passes to a render graph:

| Pass | What it does | Switched off by |
|---|---|---|
| `light of the sky` | cubes for reflections and for diffuse light; only when the sky changed | |
| `cloud shapes` * | the picture that clouds are made of; once | |
| `shadows of the sun` | up to 4 cascades for the brightest `DirectionalLight` with shadows | `shadow_size` 0 |
| `shadows of lights` | one texture for all point and spot lights, cut into tiles; important lights get larger ones | `local_shadow_size` 0 |
| `cover from above` * | heights around the camera, 1024 x 1024 pixels: what lies below something stays dry. Drawn again only when something solid moved | `Weather.wetness` and `puddles` 0 |
| `depth` | depth of everything solid, and motion for temporal anti-aliasing and `motion_blur`, also of skeletons | |
| `light grid` | lists the lights of each of 16 x 9 x 24 parts of the view, at most 64 per part | |
| `occlusion`, `smooth occlusion` | ambient occlusion from the depth, at half size | `ambient_occlusion` |
| `last light`, `depth of things`, `bounced light`, `calm bounced light` * | light between surfaces, at half size: the last picture where its things are now, how deep narrow things are (a blade of grass hides as much as it is wide), 24 looks per pixel into the neighbourhood, then the mean with neighbours and the last pictures. Replaces the two passes above. Replaced by the next two without `bounce_light` in the settings | `bounce_light` and `ambient_occlusion` |
| `open sky`, `calm open sky` * | when a scene sets `bounce_light`, but only `ambient_occlusion` is on, as on `medium`: how much of the sky is open and in which direction, at half size. 10 looks per pixel along one line, then the mean of 16 neighbours and the last pictures | `ambient_occlusion` |
| `near shade` * | brings one of the two to full size and adds fine shadows of the sun: at most 12 looks per pixel. Replaces `smooth occlusion` | `contact_shadows`, `bounce_light` |
| `fog light`, `fog` * | light in the fog, in cells: 249 thousand, 0.9 or 3.1 million. Their number does not depend on the size of the picture. In step 1 each picture finds the light of one half of them | `volumetric_fog` 0 |
| `scene` | lit surfaces and the sky, then, unless there are reflections, transparent things and particles from back to front | |
| `find reflections`, `blurred picture`, `trace reflections`, `calm reflections`, `reflections` * | the first one looks whether anything in the picture is smooth or wet enough; if not, the others have nothing to do. Then one ray per pixel through the depth, in half size (steps 1 and 2) or full: at most 24, 40 or 64 steps. The last one adds the result to the picture, without a copy | `reflections` 0 |
| `below the water`, `water` * | a copy of the solid picture and its depth, then all [`Water`](components.md#water) with one draw call each. A pixel of water costs a ray through the picture with 12, 28 or 48 steps | |
| `transparent` * | transparent things and particles, after the reflections | |
| `temporal anti-aliasing`, or `temporal upscaling` * | mixes in the last frames. The second also makes the picture as large as the screen; everything after it has that size. It keeps the depth of the last picture, see below | `anti_aliasing`, `upscaling` |
| `focus`, `focus tiles`, `focus blur`, `focus fill`, `focus result` * | blur of the lens, at half size with 21, 42 or 105 samples | `depth_of_field` 0 |
| `motion tiles`, `motion blur` * | blur of motion with 12 samples, only where something moves | `motion_blur` |
| `count brightness`, `exposure` * | automatic exposure, on the graphics card alone | |
| `bloom down`, `bloom up` | light that spreads around bright places | `bloom` 0 |
| `tone mapping`, `smooth edges` | exposure is in the light already; colours of the `Environment`, then to those of the screen | |
| `lines` | debug lines | |

Passes with a star run only when the scene asks for them, in its `Environment`, `Camera3D` or with a `FogVolume`. Without that, they cost neither time nor memory in any quality: `SceneRenderer3D::passes` and `RenderStats3D::picture_memory` tell, and a test checks it.

Memory of the graphics card for the pictures between the passes, in MB at 1920 x 1080. Shadow maps, models and images come on top. An effect that has been off for 30 pictures gives its part back.

| | `low` | `medium` | `high` | `ultra` |
|---|---|---|---|---|
| without any effect | 12 | 57 | 57 | 65 |
| volumetric fog | 0 | 6 | 21 | 71 |
| reflections | 0 | 34 | 34 | 88 |
| contact shadows | 0 | 6 | 6 | 6 |
| bounce light | 0 | 16 | 50 | 50 |
| depth of field | 16 | 28 | 28 | 28 |
| motion blur | 0 | 16 | 16 | 16 |
| all together | 28 | 148 | 171 | 278 |

`"upscaling": "temporal"` keeps the depth of the last picture: 8 MB at full size, which `ultra` has in its first row, 3 MB at a `render_scale` of 0.62.

- **Render graph** (`src/render_graph.hpp`, private): a pass names the textures and buffers that it reads and writes, each with its state. The graph finds the order, the barriers, passes that nobody needs, and shares the memory of short-lived textures. Its mistakes name the pass and the resource.
- **Colours** are linear, 16 bit float, and already multiplied with the exposure, so real light values fit.
- **Materials** follow the metallic-roughness model of glTF, with the light that bounces between small facets, so that a surface never gives back more light than it gets. Transparent things cast no shadow. A `color` with alpha below 255 makes any material transparent.
- **Light and fog for all shaders** are in `shaders/scene/light.slang` and `fog.slang`: everything that is drawn into the lit picture includes them, so a new kind of surface has shadows, reflected sky and fog at once.
- **Temporal upscaling** (`upscaleFragment` in `post.slang`) decides for each pixel how much of the last pictures is still true. What something else covered then, by the depth of the last picture, starts anew: a colour alone does not tell, a leg in front of leaves is as dark as some of the leaves. What moves by parts of a pixel keeps a shorter memory and sharper samples of it, or fine patterns would blur a little more in every picture. A place with few pictures takes some of its neighbours, so that hair does not start as single dots. `"simple"` only limits the colours, so a faint trail can stay behind things that move in front of a pattern.
- **Cuts**: when the camera turns by more than 30 degrees or moves by more than 4 metres from one picture to the next, fog, reflections, light between surfaces and temporal upscaling forget the last pictures, and there is no motion blur in that picture. Nothing needs to be called.
- **Fog** (`scene_fog.cpp`): a formula by distance and height, or with `volumetric_fog` a grid in the shape of the view. Each cell gets its light from the shadow maps and the light grid, at another place inside of it in every picture, and nine tenths of the last picture. Without `fog_light` both give the same fog.
- **Reflections, bounced light and contact shadows** (`scene_reflections.cpp`, `scene_near.cpp`) know only the picture. What is outside or hidden has no effect, and the sky takes its place. When reflections are on, the pass `scene` also writes normal, roughness and the mirrored part of the light of every pixel.
- **Effects of the camera** (`scene_lens.cpp`) work on linear light. Automatic exposure multiplies the picture at the very end, so nothing that is kept from the last pictures has to follow it.
- **Particles** (`scene_particles.cpp`): each one remembers how it was born, and a formula gives its place, so pictures do not depend on the frame rate. They are calculated on the processor, by all threads. Random numbers come from the seed and a counter: the same steps give the same picture. They touch nothing.
- **Shadow maps** keep their contents. Each one has a number made of everything that decides how it looks: its place, and the places, meshes and skeletons in it. It is drawn again only when that number changes. The sun's maps move with the camera in large steps, so the far ones stay the same for many frames. Things that stand still therefore cost little; put `cast_shadows` off on small things that always move.
- **Left out**: what looks smaller than `min_pixels` or is further away than `MeshRenderer.draw_distance`. Changing to a simpler level of detail needs a clear difference, so nothing flickers at the border.
- **Kinds of materials** (`surfaces.slang`, `ground.slang`): skin, hair and the others are in fragment shaders of their own, so that simple materials cost what they did. When the weather is wet, every material uses the larger one, because everything gets darker and smoother.
- **Wind** (`wind.slang`, `src/wind.cpp`): the places of vertices are a formula of the time and the place, in every pass: shadows, depth, motion and light. Nothing is kept or calculated on the processor, so ten thousand plants cost as much as if they stood still. `WindField` in `wind.hpp` has the same gusts for things that move by other means.
- **Water** (`scene_water.cpp`, `water.slang`): six waves whose sum is also in `water.cpp`, without functions of the standard library that differ between systems, so that `water_at` gives the same number everywhere. The grid of its surface is finest near the camera.
- **Decals** are drawn as boxes in the pass `scene`, after the solid things. The shader finds the place below from the depth, and gives the picture the same light as a surface there. They do not change what later passes know about the surface, so a reflection keeps the roughness of the thing below.
- **Dissolving**: things at the end of their `draw_distance`, two levels of detail that change, and materials with `hashed` opacity are drawn with a part of their pixels. The pattern changes in each picture, and temporal anti-aliasing makes something half transparent of it. Without that, a fine pattern of dots stays.
- **Culling on the graphics card** (`scene_field.cpp`, `gpu_culling`, off by default): for scenes with many thousands of objects. Things that stand still are kept in buffers on the card. For each view a compute shader decides what is seen and with which level of detail, and writes the draw calls. The processor only checks that nothing changed. What moves, is transparent, has a skeleton, or has fewer than 16 equals goes the usual way, and each object changes between the two by itself: at the start of a scene at once, later after it stood still for 30 frames. It needs plain indirect draws only, so it also works on macOS. The picture is the same, except that levels of detail may change at slightly different distances. There is no occlusion culling.
- **Limits**: 4 directional lights, one of them with shadows. When there are more lights, shadow maps or particles than fit, the log says so once. There is no occlusion culling. Light bounces only between things that are close to each other and in the picture (`bounce_light`).
- **Tests** (`tests/render3d`) check numbers in the picture before tone mapping: `keep_lit_picture`. A stored picture is used only for the scene with everything in it.

#### Graphics settings

`RenderSettings3D` has all switches, and `parse_render_settings_3d` reads them from JSON. `quality` gives the start values, every other key replaces one. Unknown keys are errors. They come from `"graphics"` in `project.json`. While the game runs, `World3D::set_graphics_settings` changes them, with the same keys, from the next frame on; `graphics_settings` gives the present ones.

| Key | `low` | `medium` | `high` | `ultra` | Meaning |
|---|---|---|---|---|---|
| `render_scale` | 0.75 | 1 | 1 | 1 | size of the 3D picture, 0.25 to 2 |
| `anti_aliasing` | `"fast"` | `"temporal"` | `"temporal"` | `"temporal"` | or `"none"`. `fast` smooths the edges of a single picture and leaves the rest sharp |
| `upscaling` | `"simple"` | `"simple"` | `"simple"` | `"temporal"` | or `"temporal"`: with `anti_aliasing` `"temporal"` a picture that is drawn smaller gets back most of its details from several frames. At a `render_scale` of 1 it is the calmer kind of anti-aliasing for thin leaves and grass |
| `sharpness` | 1 | 1 | 1 | 1 | 0 to 2; 1 gives back what anti-aliasing and scaling take |
| `shadow_size` | 1024 | 1536 | 2048 | 4096 | pixels of one cascade, a multiple of 256; 0: no shadows of the sun |
| `shadow_cascades` | 2 | 3 | 4 | 4 | 1 to 4 |
| `shadow_distance` | 50 | 80 | 100 | 150 | metres |
| `local_shadow_size` | 1024 | 2048 | 4096 | 8192 | pixels for all point and spot lights together; 0: none |
| `shadow_filter` | 0 | 1 | 2 | 2 | 0: 1 sample, 1: 3 x 3 pixels, 2: 5 x 5 |
| `ambient_occlusion` | false | true | true | true | |
| `ambient_occlusion_radius` | 0.8 | 0.8 | 0.8 | 0.8 | metres |
| `bloom` | 0 | 0.04 | 0.04 | 0.04 | 0 to 1 |
| `volumetric_fog` | 0 | 1 | 2 | 3 | how fine; 0: fog is a formula without shadows, and there is no `FogVolume` |
| `volumetric_fog_distance` | 50 | 80 | 100 | 150 | metres; the formula goes on behind that. Shorter is finer |
| `reflections` | 0 | 1 | 2 | 3 | how fine; 0: only the sky is mirrored |
| `contact_shadows` | false | true | true | true | |
| `bounce_light` | false | false | true | true | |
| `depth_of_field` | 1 | 1 | 2 | 3 | how round; 0: everything is sharp |
| `motion_blur` | false | true | true | true | |
| `anisotropy` | 2 | 4 | 8 | 16 | 1 to 16 |
| `lod_pixels` | 2.5 | 1.5 | 1 | 0.7 | error in pixels at which a simpler mesh is used |
| `gpu_culling` | false | false | false | false | see above; for many thousands of objects that stand still |
| `min_pixels` | 3 | 1.5 | 1 | 0.5 | what looks smaller is not drawn; 0: everything is |
| `max_particles` | 5000 | 20000 | 50000 | 50000 | in one picture; the closest emitters come first |
| `material_detail` | 0 | 1 | 2 | 2 | 0: a [ground](#material-file) has its two strongest layers at a place and nothing has a parallax, 1: a rougher parallax |
| `texture_detail` | 1 | 1 | 1 | 1 | 0.1 to 1: how much of the size of pictures is used, in steps of a half, but never less than 512 pixels; skies stay as they are. 0.5 needs a quarter of the memory. A change loads the pictures again; those inside of models follow when the model is loaded next time |
| `wind_shadows` | false | false | true | true | shadows of plants near the camera move in the wind; their maps are then drawn in every picture |
| `still_shadows` | 0 | 0 | 0 | 0 | metres, 0 to 100. Above 0, the shadows of the sun of everything that stands still are kept in a second set of maps, and only what moves is drawn in every picture: people, vehicles, cloth in the wind. The kept ones are made again when the camera has gone so many metres. Until then, plants keep the shadow of one moment of the wind, things near the limits of `draw_distance` and `lod_distances` keep or miss theirs, and kept shadows do not follow the levels of detail. Needs as much memory as the shadow maps of the sun themselves. The two maps next to the camera are not kept while plants with shadows move in them (`wind_shadows`), so it helps most without that |
| `detail_distance` | 1 | 1 | 1 | 1 | 0.1 to 4: multiplies `draw_distance`, `fade_distance` and `lod_distances` of every `MeshRenderer`. With 0.6, a game shows less grass far away on slow computers |
| `max_lights` | 128 | 512 | 1024 | 1024 | point and spot lights in one picture, the most important first |
| `vsync` | true | true | true | true | |

**What the effects cost on small graphics cards.** On `low`, a scene that asks for everything adds two tiny passes for the exposure, and five while the lens is blurred. On `medium` it adds 17. Looks into pictures per pixel of the screen on `medium`, where most of the time goes:

| Effect on `medium` | Looks per pixel | Where |
|---|---|---|
| light in the fog | 124 thousand cells, a sixteenth of the pixels of 1920 x 1080, with one shadow look each, and one look into the result. Without temporal anti-aliasing four | everywhere |
| ambient occlusion with `bounce_light` | 2.5 (10 at half size), a mean of 4 (16 at half size), and 4 | everywhere but the sky |
| contact shadows | up to 12 | where the sun shines |
| reflections | up to 6 (24 steps at half size) | only smooth and wet surfaces. Nothing smooth in the picture: only one short look for it |
| temporal upscaling | 9 at the small picture, 10 at depth and motion, 5 at the last picture | everywhere |
| depth of field | 5 (21 at half size) | only while a camera has a `focus_distance` |
| motion blur | 12 | only where something moves |

To make a slow computer faster, change these first, in this order: `reflections` 0, `motion_blur` false, `contact_shadows` false, `volumetric_fog` 0. `render_scale` 0.67 with `upscaling` `"temporal"` draws less than half of the pixels and keeps most of the details. The benchmark of the player measures each pass.
