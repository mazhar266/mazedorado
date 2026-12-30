# Engine guide

This guide explains the ideas behind Mazedorado 3 and points to the details. If you have never used the engine, do the [2D tutorial](tutorial.md) first, and then the [3D tutorial](tutorial-3d.md) if you want to make 3D games.

A game is either 2D or 3D. Most of this guide is about both; what is different in 3D is in the section [3D](#3d).

Reference: [editor](editor.md), [Lua API](lua-api.md), [components](components.md), [file formats and architecture](architecture.md).

## A game is a folder

A game consists of data files and Lua scripts. It contains no C++, and it runs with `maze_player <folder>`. The same folder opens in the [editor](editor.md) with `maze_editor <folder>`.

| File | Contents |
|---|---|
| `project.json` | name, window, input, start scene ([format](architecture.md#projectjson)) |
| `assets.json` | the manifest: every file and its ID ([format](architecture.md#asset-manifest)) |
| scenes | what exists when a level starts ([format](architecture.md#scene-file)) |
| prefabs | templates for entities ([format](architecture.md#prefab-file)) |
| scripts | the rules of the game ([Lua API](lua-api.md)) |

Folder names are up to you. Only the manifest says where things are.

## Entities and components

An *entity* is a thing in the game. It has a name, tags and components, and nothing else. A *component* is a set of values that gives the entity one ability. The engine looks at the components to decide what to do:

| You want | Components |
|---|---|
| a picture | `Transform`, `Sprite` |
| an animated picture | `Transform`, `Sprite`, `SpriteAnimation` |
| a wall | `Transform`, `Collider` |
| a character | `Transform`, `Sprite`, `RigidBody`, `Collider`, `Script` |
| an area that notices visitors | `Transform`, `Collider` with `sensor`, `Script` |
| a label on the screen | `Transform`, `Text` with `"space": "screen"` |
| rules without a body | `Script` |

The engine has no idea of players, enemies or health. You build them from components and scripts.

**Names** are for single things: `maze.find("player")`. **Tags** are for kinds of things: `maze.find_all("enemy")`, `other:has_tag("enemy")`.

## Coordinates

This is about 2D scenes; for 3D see [below](#3d).

The unit is a pixel at zoom 1. x grows to the right and y grows down. Angles are degrees, clockwise, and 0 looks to the right.

There are two spaces. *World* space is seen through the camera. *Screen* space stays in place, with 0, 0 at the top left; use it for score, menus and messages. The size of the screen is the `window` size in `project.json` on every computer. The engine scales it to the real window.

Screen space is always drawn over world space. Inside one space, `layer` decides, then `z`. A background that follows the camera is therefore a world sprite that a script moves; see `scripts/parallax.lua` in the platformer sample.

## Scenes, prefabs and scripts

A *scene* lists the entities at the start. A *prefab* describes one entity that you need many times. A scene can contain instances of a prefab and change some fields. A script creates more with `maze.spawn`.

Choose like this:

- Exists once and is always there: write it into the scene.
- Exists several times, or appears while playing: make a prefab.
- Exists for a moment and is very simple: `maze.create` in a script.

`maze.scene.load` changes the scene. All entities and timers end. What must survive goes into the table `maze.state`; what must survive the end of the program goes through `maze.save`.

### Organizing scripts

Each entity has at most one script. Patterns that the samples use:

- **One script for the rules.** An entity without a picture has a script that counts points and decides when the game ends (`game.lua` in the shooter, `level.lua` in the platformer).
- **Events instead of direct calls.** The enemy says `maze.events.emit("enemy_killed", points)`. It does not need to know who counts.
- **Calls when there is exactly one receiver.** A bullet does `other:call("take_damage", 10)`. If the target has no such function, nothing happens.
- **Shared code in modules.** `require("scripts/unit")` returns a table with functions, used by every vehicle of the tank game.
- **Numbers in properties.** One `enemy.lua` with different `properties` in three prefabs makes three kinds of enemies.

Order inside a step: `on_update`, then physics, then `on_contact_begin` and `on_contact_end`, then `on_late_update`. Set velocities in `on_update`. Let things that follow other things move in `on_late_update`. The full list is in [frame order](architecture.md#frame-order).

## Time

The logic runs in steps of equal length, 60 per second, on every computer. Drawing happens as often as the screen can and blends between two steps, so movement is smooth. For you this means:

- `dt` is always the same. Still multiply by it: "100 units per second" is easier to read than "1.67 per step".
- Use `maze.timer.after` and `maze.timer.every` instead of counting.
- Use `entity:teleport` when a thing jumps to another place. `set_position` would be drawn as a fast movement.

`maze.scene.set_paused(true)` stops time. Scripts with `runs_when_paused = true` continue; a menu needs that.

## Physics

An entity with a `Collider` is solid and does not move. With a `RigidBody` in addition it moves. Give it a velocity and the engine stops it at walls and reports contacts.

- For characters use a dynamic body with `"fixed_rotation": true`, and set `friction` 0 on the collider, or they stick to walls.
- For moving platforms and lifts use `"type": "kinematic"`.
- For coins, triggers and shots use `"sensor": true`. Two sensors do not notice each other.
- A game seen from above has gravity `[0, 0]`, which is the default. A platformer sets `physics.gravity`, for example `[0, 900]`.

*Collision layers* decide who meets whom. Give each kind of collider a `layer` name and list its partners in `collides_with`. **Both sides must agree.** In the shooter, `player_shot` collides with `enemy` and `wall`, so shots do not hit the player who fired them.

To ask about the world without touching it, use `maze.physics.overlap_box`, `overlap_circle` and `raycast`. The platformer finds the ground below the feet that way.

`maze.debug.show_colliders(true)` draws all colliders.

## 3D

A 3D game has `"version": 2` and `"dimension": "3d"` in `project.json` and in its scenes. Entities, prefabs, scripts, events, timers, input, sound and saving are the same as in 2D. This is different:

| | 2D | 3D |
|---|---|---|
| Unit | pixel | metre |
| Axes | x right, y **down** | x right, y **up**, forward is **-z** |
| Position in Lua | `x, y` | `x, y, z` |
| A picture | `Sprite`, `Shape` | `MeshRenderer`: a model file, or a box, sphere, plane, cylinder, capsule |
| Animation | `SpriteAnimation` | `Animator`, with the animations of the model |
| Camera | `Camera`, may be missing | `Camera3D`, always needed |
| Light | none | `DirectionalLight`, `PointLight`, `SpotLight`, and the sky of `Environment` |
| Physics | `RigidBody`, `Collider` | `RigidBody3D`, `Collider3D`, and `CharacterController3D` for people |
| Gravity | none until you set it | 9.81 downwards |
| A level | `Tilemap` | entities, or a model with a `Collider3D` of the shape `mesh` |

`Text`, `Sprite` and `Shape` exist in 3D scenes too. They lie flat on the screen and use screen units, as in 2D: that is how you make scores and menus.

What you should know:

- **A position is the middle of a box or a ball, but the feet of a character.** So the visible part of a character is a child entity. A model with its feet at 0, 0, 0 needs no offset; a capsule needs half of its height. As a child it can also turn without turning the character.
- **Parents are normal in 3D.** A lamp and its light, a hand and a sword, a car and its camera: a child goes where its parent goes ([parents and children](architecture.md#parents-and-children)). They exist in 2D too.
- **Weights are real.** A box of 1 metre without a `mass` weighs 1000 kilograms, like water. Give crates a `mass`.
- **Models** are glTF files, `.glb` or `.gltf`, which Blender exports. Their front is often +z: turn them with `"options": { "rotation": [0, 180, 0] }` in the manifest. The names of their animations are the names you use in `Animator`.
- **Materials** are small JSON files with colour, roughness, metal and glow ([format](architecture.md#material-file)). They can replace those of a model.
- **A glowing material gives no light.** Put a `PointLight` with it. Shadows of point and spot lights cost time; switch `cast_shadows` on for a few.
- **Turning**: use `look_at`, `face` and `turn`, not additions to three angles.

A character with a camera that follows is built step by step in the [3D tutorial](tutorial-3d.md), and complete in [A third person game](lua-api.md#a-third-person-game). *Warm by Nightfall* in the [samples](../samples/README.md) is a whole game.

### Land, plants, weather and water

- **Ground**: one mesh with a material of the kind [`ground`](architecture.md#material-file): up to four pictures, and a mask that says where each one is. Paths, grass and mud then grow into each other, which patches of other meshes on top never do.
- **Grass** by the thousand is one entity. Put one tuft into a model and draw it at many places with the glTF extension `EXT_mesh_gpu_instancing`. Two layers look dense and stay cheap: real blades up to 25 metres (30 blades of 5 triangles for a tuft, 6 to 9 tufts per square metre), and crossed cards with a picture of the same blades behind them, as `lod_models` of an entity with an empty `model` that begins at 10 metres. Give both a `fade_distance`, switch off `simplify` for them in the manifest, and set `"gpu_culling": true`.
- **Colours of plants**: young leaves are brighter and more yellow than one thinks, about `[116, 154, 52]` in the middle of a blade and `[160, 190, 85]` at its tip; the root is dark. `translucency` 0.7 to 0.9 lets them glow against the light. Trees and hedges need the kind `foliage`, too.
- **Wind** needs to know what is fixed: `wind_data` `"alpha"` with 0 in the vertex colour at the root and 255 at the tip works for everything from grass to laundry. People get a [`PlantBender`](components.md#plantbender).
- **Rain** is a [`Weather`](components.md#weather) with `wetness`, `puddles` and `rain`, and a `ParticleEmitter3D` for the drops. Roofs keep the ground below them dry by themselves.
- **[Water](components.md#water)** needs land that goes on below it. Tracks, stains and fallen leaves are [decals](components.md#decal).

### Quality and speed

`"graphics": { "quality": "low" }` in `project.json` sets the start value; `medium`, `high` and `ultra` look better and need a faster graphics card. Let the player choose with `maze.graphics.set` ([graphics settings](lua-api.md#graphics-settings)). To measure a game, run it with `--benchmark times.json` ([benchmark](architecture.md#benchmark)): the file has the time of each part of the picture.

3D needs a graphics card with a driver for Vulkan 1.2 or Direct3D 12, or a Mac with macOS 13.3 or newer. 2D games run without all that.

## Tiled maps

Tiled maps are for 2D scenes. Make maps with [Tiled](https://www.mapeditor.org) and save them as `.tmj`. Tilesets can be inside the map or separate `.tsj` files. List the map and the tileset *images* in the manifest, and put a `Tilemap` component in the scene.

- Mark tiles as solid with the custom property `solid` on the tile, or a whole layer with `collision`.
- To draw a layer over the characters, such as tree tops, give it the custom property `layer` ([details](components.md#tilemap)).
- Put starting points, enemies and doors on an *object layer*. The engine does not create anything from it. Your script reads it with `maze.tilemap.objects` and spawns what fits. `level.lua` in the platformer and `world.lua` in the RPG show this.

## Window

`window` in `project.json` sets the size of the screen in units, and how large the window is at the start. Players switch to full screen and back with Alt+Enter or F11 in every game. A menu does it with [`maze.window.set_fullscreen`](lua-api.md#mazewindow). The events `window:focus_lost` and `window:focus_gained` tell a script that the player went to another program, for example to open the pause menu.

In a window of another shape, such as 21:9 or 16:10, the picture has black bars at two sides. A 3D game can fill the window instead:

1. Write `"fit": "expand"` in `window` of `project.json`, or choose **Other window shapes: Fill the window** in the project settings of the editor.
2. Give each thing on the screen an [`anchor`](components.md#anchor): `[1, 0]` for the top right corner, `[0.5, 0.5]` for a menu in the middle.
3. Try some shapes: `maze_player my-game --window 1720x720`, `960x720` and `1152x720`.

[Window shapes](architecture.md#window-shapes) has the details. *Warm by Nightfall* does it in `scripts/hud.lua` and `scripts/menu.lua`.

`"icon": "images/icon.png"` in `project.json` gives the window a picture. This key needs `"version": 2` and `"dimension"` in the file, also for a 2D game (`"dimension": "2d"`).

## Input

Scripts ask for named *actions* and *axes*, never for keys. `project.json` binds them to keyboard, mouse and gamepad. `pressed` is true in one step only, `down` as long as the key is held. The names of keys, mouse buttons and gamepad parts are in the table [Bindings](architecture.md#bindings).

## Sound

Use `maze.audio.play` for effects and `maze.audio.play_music` for music. An `AudioSource` component is for a sound that belongs to a thing, such as an engine: it ends when the entity is destroyed. Mark long files with `"stream": true` in the manifest.

## Saving

`maze.save.write("slot", table)` writes a table of numbers, strings, booleans and tables. Entities cannot be saved, so keep the state of your game in one table, separate from the entities. The RPG sample does that in `scripts/game.lua`: the whole game is `maze.state.game`, and saving writes that one table.

## Finding errors

- Errors appear in the terminal and in the log file, with script, line and entity.
- Save a script while the game runs, and the new code is used at once ([hot reload](architecture.md#hot-reload)).
- `maze.log.info(...)` or `print(...)` shows values.
- `maze_player my-game --scene scenes/level2` starts with another scene.

### Testing without playing

`maze_player` can play from a file and take a picture ([options](architecture.md#maze_player)):

```
maze_player samples/platformer --fixed --hidden --strict --input replay.json --frames 600 --screenshot end.png
```

With `--fixed`, the same input gives the same game, as long as the scripts do not use chance or the clock. Call `math.randomseed(1)` at the start when you need chance to repeat. The repository has such recordings for each sample in `samples/<game>/tests`; packages leave most of them out.

## Publishing

A finished game is one folder with the player in it:

```
Star Catcher/
  maze_player          (maze_player.exe on Windows)
  licenses/            from the package of the engine
  LICENSE              from the package of the engine
  game/                your folder, renamed to "game"
    project.json
    ...
```

1. Take `maze_player` from the package for the system of your players. Each system needs its own: a Windows program does not run on a Mac.
2. Put your folder beside it and name it `game`. A double click on `maze_player` then starts your game. (It also starts a `project.json` that lies directly beside it.)
3. On macOS, 3D games also need `libMoltenVK.dylib` from the package beside the program.
4. Add `LICENSE` and the folder `licenses` of the package, and the licence files of fonts, pictures, models and sounds that you did not make yourself. Nothing else is asked for: you may sell your game and keep its source closed.
5. Try it in a new, empty folder, best on another computer. `id` in `project.json` names the folder for saved games, so do not change it after the first release.

You may give the program another name, such as `star-catcher.exe`. When a game cannot start, the player shows a box with the reason and the place of the log file. Ask your players for that file.
