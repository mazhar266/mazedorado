# Lua API

Scripts are Lua 5.4. All engine functions are in the global table `maze`. Positions, sizes and velocities are passed and returned as separate numbers, not as tables. Units and component fields are in [components.md](components.md).

`name?` marks an argument that may be left out. A wrong argument raises an error that names the function and the argument. That includes an asset ID that is not in the manifest or has another type, numbers that are infinite or not a number, and text that is not valid UTF-8.

## Script files

An entity's script returns a table. The engine makes one instance per entity and calls these functions if they exist:

```lua
local Player = {
    -- Defaults. A scene or prefab can replace each value.
    properties = { speed = 120, bullet = "prefabs/bullet" },
}

function Player:on_start()
    self.health = 100
end

function Player:on_update(dt)
    local x = maze.input.axis("move_x")
    local y = maze.input.axis("move_y")
    self.entity:set_velocity(x * self.properties.speed, y * self.properties.speed)
    if maze.input.pressed("fire") then
        local px, py = self.entity:position()
        maze.spawn(self.properties.bullet, { x = px, y = py })
    end
end

function Player:on_contact_begin(other, contact)
    if other:has_tag("enemy") then self:take_damage(10) end
end

function Player:take_damage(amount)
    self.health = self.health - amount
    if self.health <= 0 then self.entity:destroy() end
end

return Player
```

| Function or field | When |
|---|---|
| `on_start()` | once, before the first `on_update`. For an entity spawned during a step, that is the next step |
| `on_update(dt)` | every step, before physics. `dt` is always the length of a step |
| `on_late_update(dt)` | every step, after physics, contacts and animation. For things that follow others, such as health bars |
| `on_contact_begin(other, contact)` | two colliders touch. `other` is always valid here |
| `on_contact_end(other, contact)` | they part. `other:valid()` is false if it was destroyed |
| `on_animation_end(clip)` | a clip that does not loop has played for its full duration, including its last frame |
| `on_destroy()` | inside `entity:destroy()`, while the entity still exists: all its functions work. Also called when `on_start` has not run yet. Not called when the scene changes or the game ends |
| `on_reload()` | after the file was changed and loaded again |
| `runs_when_paused` | set to `true` to get `on_update` and `on_late_update` while the game is paused |

A contact or animation end that comes before `on_start` is delivered right after it. Of the two scripts in a contact, one is called first. If it destroys its own entity, the other script gets neither `on_contact_begin` nor `on_contact_end` for it. So put what both sides need into one of them, for example `other:call("take_damage", 10)` before `self.entity:destroy()`.

In every function, `self.entity` is the entity and `self.properties` its own copy of the properties. Other fields of `self` are free to use. Functions of the script are found through `self`, as in `self:take_damage(10)`.

`contact` is a table: `sensor` (bool), and for contacts between two colliders that are not sensors, at the begin, `x`, `y` (world position) and `normal_x`, `normal_y`. The normal points from `other` to this entity: standing on the ground gives `normal_y = -1`.

## maze

| Function | Returns | Notes |
|---|---|---|
| `maze.spawn(prefab, options?)` | entity | see below |
| `maze.create(definition)` | entity | an entity in scene file form, for example `{ name = "bar", components = { Transform = {}, Shape = { size = {32, 4} } } }` |
| `maze.find(name)` | entity or `nil` | the first with this name |
| `maze.find_all(tag)` | list of entities | empty when there are none |
| `maze.quit()` | | ends the program after this frame |
| `maze.state` | table | a free table that survives scene changes, for score, inventory and the like |

`options` of `maze.spawn`, all optional: `x`, `y`, `rotation`, `velocity_x`, `velocity_y`, `name`, `tags` (list), `properties` (table, merged with the prefab's script properties) and `components` (table by component name, replaces single fields). An unknown key is an error.

Once `destroy` was called on an entity, `find`, `find_all` and physics queries no longer return it, and its script gets no more callbacks.

The new entity and its script instance exist at once, so `maze.spawn(...):script().owner = self.entity` works. `on_start` follows in the next step.

## Entities

Call with a colon: `entity:destroy()`. Handles can be compared with `==` and used as table keys. Every function except `valid` raises an error if the entity is not valid.

| Function | Returns | Notes |
|---|---|---|
| `valid()` | bool | false as soon as `destroy` was called |
| `destroy()` | | runs `on_destroy`; the entity disappears before the next physics step or at the end of this step. Calling it again on the same handle from `on_destroy` is ignored |
| `name()` | string | `""` when it has none |
| `set_name(name)` | | |
| `has_tag(tag)` | bool | |
| `add_tag(tag)`, `remove_tag(tag)` | | |
| `position()` | x, y | |
| `set_position(x, y)` | | drawn as a movement |
| `teleport(x, y)` | | drawn as a jump |
| `rotation()` | degrees | |
| `set_rotation(degrees)` | | |
| `scale()` | x, y | |
| `set_scale(x, y)` | | |
| `velocity()` | x, y | needs a `RigidBody`, like the next four |
| `set_velocity(x, y)` | | |
| `apply_impulse(x, y)` | | changes the velocity at once by impulse / mass |
| `apply_force(x, y)` | | for this step |
| `mass()` | number | density times area in square meters; 0 for bodies that are not dynamic. A new body has its mass after its first physics step |
| `play(clip, restart?)` | | plays a clip of `SpriteAnimation`. If the clip already plays, does nothing unless `restart` is true. A clip that reached its end starts again |
| `has(component)` | bool | |
| `get(component, field?)` | table, or value of the field | a copy: changing it does not change the component. `nil` when the entity does not have the component |
| `set(component, fields)` | | sets the given fields. Error if the component is missing. New `properties` of `Script` also reach the script's `self.properties`; another `script` makes a new instance |
| `add(component, fields?)` | | adds it, or sets the fields if it exists |
| `remove(component)` | | |
| `script()` | table or `nil` | the entity's script instance, the `self` of its functions |
| `call(name, ...)` | what the function returns | calls a function of the entity's script; does nothing and returns `nil` if there is no script or no such function |

In `get`, `set`, `add` and `maze.create`, field values have the JSON form as Lua tables: `entity:set("Sprite", { color = {255, 0, 0}, flip_x = true })`.

## maze.input

Actions and axes are defined in `project.json`.

| Function | Returns | Notes |
|---|---|---|
| `down(action)` | bool | is held |
| `pressed(action)` | bool | went down in this step |
| `released(action)` | bool | went up in this step |
| `axis(axis)` | -1 to 1 | |
| `mouse()` | x, y | world position |
| `mouse_screen()` | x, y | screen units |
| `wheel()` | number | steps scrolled in this step, up is positive |
| `gamepad_connected()` | bool | |

## maze.physics

`filter` is an optional table: `layers` (list of collision layers, default all), `ignore` (an entity), `sensors` (`true` to include sensors).

| Function | Returns | Notes |
|---|---|---|
| `raycast(x1, y1, x2, y2, filter?)` | hit or `nil` | the closest: `entity`, `x`, `y`, `normal_x`, `normal_y`, `distance` |
| `overlap_box(x, y, width, height, filter?)` | list of entities | x, y is the centre |
| `overlap_circle(x, y, radius, filter?)` | list of entities | |
| `set_gravity(x, y)` | | units per second squared. Stays until changed, also in the next scene |
| `gravity()` | x, y | |

A solid tilemap is found as its tilemap entity. Checking for ground below a player 32 units high:

```lua
local x, y = self.entity:position()
local on_ground = #maze.physics.overlap_box(x, y + 17, 20, 4, { ignore = self.entity }) > 0
```

## maze.audio

| Function | Returns | Notes |
|---|---|---|
| `play(sound, options?)` | voice | options: `volume` (1), `pitch` (1), `loop` (false). Very low pitches are raised to a minimum between 0.02 and 0.1, depending on the file |
| `stop(voice)` | | |
| `set_volume(voice, volume)` | | |
| `playing(voice)` | bool | |
| `play_music(sound, options?)` | | options: `volume` (1), `fade` (0 seconds), `loop` (true). Continues across scenes |
| `stop_music(fade?)` | | |
| `set_master_volume(volume)`, `set_sfx_volume(volume)`, `set_music_volume(volume)` | | 0 to 1 |

## maze.scene

| Function | Returns | Notes |
|---|---|---|
| `load(scene)` | | loads in the background, then switches between two steps |
| `loading()` | bool | |
| `current()` | asset ID | |
| `set_paused(paused)` | | stops physics, animation, timers and scripts without `runs_when_paused`. A scene change ends the pause |
| `paused()` | bool | |

## maze.camera

| Function | Returns | Notes |
|---|---|---|
| `to_world(x, y)` | x, y | from screen units |
| `to_screen(x, y)` | x, y | from world units |
| `bounds()` | x, y, width, height | the visible part of the world |
| `screen_size()` | width, height | |

Change the camera itself through its entity: `maze.find("camera"):set("Camera", { zoom = 2 })`.

## maze.tilemap

`entity` is an entity with a `Tilemap`. If its map is not loaded yet, these functions wait for it.

| Function | Returns | Notes |
|---|---|---|
| `size(entity)` | width, height | world units |
| `objects(entity, layer)` | list | objects of an object layer. Each has `id`, `name`, `type`, `x`, `y` (centre, world), `width`, `height`, `rotation`, `properties` (table). Empty if there is no such layer |
| `tile(entity, layer, x, y)` | tile ID | at a world position; 0 for none |
| `solid(entity, x, y)` | bool | at a world position |

```lua
for _, coin in ipairs(maze.tilemap.objects(map, "coins")) do
    maze.spawn("prefabs/coin", { x = coin.x, y = coin.y })
end
```

## maze.timer

Timers count game time: they stop during a pause and end when the scene changes. With `owner`, a timer also ends when that entity is destroyed. Timers and event handlers made by the startup script end when the first scene starts.

| Function | Returns | Notes |
|---|---|---|
| `after(seconds, fn, owner?)` | timer | calls `fn()` once |
| `every(seconds, fn, owner?)` | timer | calls `fn()` again and again, at most once per step; return `false` from it to stop |
| `cancel(timer)` | | ignored if it has ended |

## maze.events

Messages between scripts. Handlers end when the scene changes, and with `owner` also when that entity is destroyed.

| Function | Returns | Notes |
|---|---|---|
| `on(name, fn, owner?)` | handler | |
| `off(handler)` | | |
| `emit(name, ...)` | | calls all handlers at once with the arguments |

## maze.save

Saved games are JSON files in the user's preference folder for this game. A slot name has 1 to 64 letters, digits, `_` or `-`, and cannot be a path; another name raises an error.

Names that Windows reserves for devices (`CON`, `PRN`, `AUX`, `NUL`, `COM1` to `COM9`, `LPT1` to `LPT9`, in upper or lower case) are not valid slot names on any system.

| Function | Returns | Notes |
|---|---|---|
| `write(slot, data)` | `true`, or `nil` and a message | `data` is a table |
| `read(slot)` | table, or `nil` and a message | no message if there is no such slot |
| `exists(slot)` | bool | |
| `delete(slot)` | `true`, or `nil` and a message | |
| `list()` | list of slot names | |

Data may contain numbers, strings, booleans and tables. A table is either a list with the keys 1 to n or has only string keys; anything else, a table that contains itself, and more than 100 tables inside each other raise an error. Strings must be UTF-8. An empty table is read back as an empty table. Entities cannot be saved: save their positions and values.

## maze.text

Text is UTF-8 everywhere: names, tags, `Text` fields, save data and the log can hold any language. Only asset IDs and save slot names are limited to simple letters.

Lua's own functions `#`, `string.sub`, `string.upper`, `string.lower` and `string.reverse` work on bytes. A letter such as `ä`, `ক` or an emoji has several bytes, and `string.sub` can cut it in half; the engine refuses such text. Joining with `..`, comparing with `==`, and `string.find(text, part, 1, true)` are safe for any text.

These functions count whole visible characters: a letter together with its accents and vowel signs, a conjunct such as `ক্ষ`, or a joined emoji.

| Function | Returns | Notes |
|---|---|---|
| `length(text)` | number | |
| `sub(text, first, last?)` | string | from character `first` to `last`, both included. As in `string.sub`, 1 is the first and -1 the last character; without `last`, up to the end |

A dialogue that appears letter by letter:

```lua
local Dialogue = { properties = { text = "আমি বাংলায় গান গাই", per_second = 20 } }

function Dialogue:on_start()
    self.length = maze.text.length(self.properties.text)
    self.time = 0
end

function Dialogue:on_update(dt)
    self.time = self.time + dt
    local shown = math.min(math.floor(self.time * self.properties.per_second), self.length)
    if shown ~= self.shown then
        self.shown = shown
        self.entity:set("Text", { text = maze.text.sub(self.properties.text, 1, shown) })
    end
end

return Dialogue
```

`utf8.len`, `utf8.codes` and `utf8.char` work on single code points, which can be parts of a visible character.

## maze.time, maze.math, maze.log, maze.debug

| Function | Returns | Notes |
|---|---|---|
| `maze.time.now()` | seconds | game time since the scene started, without pauses |
| `maze.time.step()` | seconds | length of a step |
| `maze.time.fps()` | number | frames drawn per second |
| `maze.math.clamp(v, min, max)` | number | |
| `maze.math.lerp(a, b, t)` | number | |
| `maze.math.length(x, y)` | number | |
| `maze.math.distance(x1, y1, x2, y2)` | number | |
| `maze.math.normalize(x, y)` | x, y | 0, 0 stays 0, 0 |
| `maze.math.angle(x, y)` | degrees | direction of the vector: 0 is right, 90 is down |
| `maze.math.direction(degrees)` | x, y | the opposite, length 1 |
| `maze.log.debug(...)`, `info(...)`, `warn(...)`, `error(...)` | | arguments are joined with spaces; bytes that are not UTF-8 are shown as `�`. `print` is the same as `info` |
| `maze.debug.show_colliders(show)` | | |
| `maze.debug.colliders_shown()` | bool | |

## Lua libraries and modules

Available: the basic functions, `math`, `string`, `table`, `utf8`, `coroutine`, and `os.time`, `os.date`, `os.clock`, `os.difftime`.

Not available: `io`, `debug`, `package`, the rest of `os`, `load`, `loadfile`, `dofile`, `loadstring`, `collectgarbage`, `string.dump` and the metatable field `__gc`.

`require(id)` loads another script by its asset ID, such as `require("scripts/items")`, runs it once and returns its value. Modules survive scene changes.

A callback that runs for more than 2 seconds is stopped with an error, which `pcall` does not catch. Everything it calls counts, such as event handlers, but not the time to load files. One call of a library function cannot be interrupted: a slow pattern in `string.find` runs to its end.

These limits catch mistakes. They are **not** a protection against hostile scripts: there is no limit on memory, so a script can use up all of it, and a slow library function can stop the program for good. Run only games you trust, as you would with any other program.

## Errors

An error is logged with the script ID, line, entity and call stack:

```
scripts/player:12: attempt to index a nil value (local 'target')
  entity "player", on_update
```

The script of that entity then stops until its file is changed; if the error was in `on_start`, that runs again then. The rest of the game goes on. An error in a timer or event handler ends that timer or handler. `maze_player --strict` ends the program instead.

## Hot reload

When a script file changes, the engine runs it again and replaces the functions of all instances. `self` keeps its data, and `on_reload` is called. `properties` that were added get their default value; existing ones keep their current value. If the new file has an error, the old version stays. A module loaded with `require` is replaced in the same way if it returns a table; its data fields are replaced too. The table itself stays the same, so scripts that keep it in a local variable see the new functions. Local variables of a file start again with their first value.
