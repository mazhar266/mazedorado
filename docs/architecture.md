# Architecture

Mazedorado 2 is a set of C++20 libraries and two programs built on them: `maze_player`, which runs any game, and the editor. A game is a folder with data and Lua scripts; it contains no C++.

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
| `runtime` | `Engine`, `project.json`, the `maze_player` program | all above | - |

`runtime` is owned by the core developer. Third-party libraries other than nlohmann/json are linked privately: their headers do not appear in public headers.

`core`, `platform`, `ecs`, `assets` and `scene` do not know about 2D. Version 3 can reuse them. The engine has no game rules: no health, damage, enemies or projectiles.

Conventions:

- Functions that can fail return `Result<T>`. Exceptions from libraries are caught inside the module.
- Coordinates are world units (one unit is one pixel at zoom 1), y down. Angles are degrees, positive looks clockwise. Times are seconds.
- Private members in public headers belong to the module's developer. The public part is the contract.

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

A prefab is one entity. Things made of several entities are spawned by a script.

## Component registry

`ComponentRegistry` describes each component type: its name, fields, types, limits, and how to read and write it as JSON. Each module has a `register_*_components` function. The scene format, the editor's inspector and the Lua functions `entity:get`, `set` and `add` all work through it, so none of them has code for a specific component.

A C++ program can add its own components, asset types and systems in the `setup` function of `Engine::create`.

`Name`, `Tags` and `PrefabInstance` are stored as `name`, `tags` and `prefab` of the entity. `PreviousTransform` is never stored.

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
