# Engine guide

This guide explains the ideas behind Mazedorado 2 and points to the details. If you have never used the engine, do the [tutorial](tutorial.md) first.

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

## Tiled maps

Make maps with [Tiled](https://www.mapeditor.org) and save them as `.tmj`. Tilesets can be inside the map or separate `.tsj` files. List the map and the tileset *images* in the manifest, and put a `Tilemap` component in the scene.

- Mark tiles as solid with the custom property `solid` on the tile, or a whole layer with `collision`.
- To draw a layer over the characters, such as tree tops, give it the custom property `layer` ([details](components.md#tilemap)).
- Put starting points, enemies and doors on an *object layer*. The engine does not create anything from it. Your script reads it with `maze.tilemap.objects` and spawns what fits. `level.lua` in the platformer and `world.lua` in the RPG show this.

## Input

Scripts ask for named *actions* and *axes*, never for keys. `project.json` binds them to keyboard, mouse and gamepad. `pressed` is true in one step only, `down` as long as the key is held. The names of keys are in [`input.hpp`](../engine/platform/include/maze/platform/input.hpp).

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

With `--fixed`, the same input gives the same game, as long as the scripts do not use chance or the clock. Call `math.randomseed(1)` at the start when you need chance to repeat. Each sample has replays in its `tests` folder.

## Publishing

Give players `maze_player` and your folder. Add the licence files of fonts, pictures and sounds that you did not make yourself.
