# Lua API

Scripts are Lua 5.4. All engine functions are in the global table `maze`. Positions, sizes and velocities are passed and returned as separate numbers, not as tables. Units and component fields are in [components.md](components.md).

All functions work in 2D and 3D scenes unless it says otherwise. **The scene decides how many numbers belong to a position**: two in a 2D scene, three in a 3D scene. [3D scenes](#3d-scenes) lists the differences and has a complete example.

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
| `on_animation_end(clip)` | a clip that does not loop has played for its full duration, including its last frame. In 3D also for an overlay |
| `on_animation_event(name, animation)` | 3D: the animation has reached a moment with a name, such as a footstep. The names are in the [manifest](architecture.md#asset-manifest) |
| `on_destroy()` | inside `entity:destroy()` of this entity or of one above it, while the entity still exists: all its functions work. Also called when `on_start` has not run yet. Not called when the scene changes or the game ends |
| `on_reload()` | after the file was changed and loaded again |
| `runs_when_paused` | set to `true` to get `on_update` and `on_late_update` while the game is paused |

A contact or animation end that comes before `on_start` is delivered right after it. Of the two scripts in a contact, one is called first. If it destroys its own entity, the other script gets neither `on_contact_begin` nor `on_contact_end` for it. So put what both sides need into one of them, for example `other:call("take_damage", 10)` before `self.entity:destroy()`.

In every function, `self.entity` is the entity and `self.properties` its own copy of the properties. Other fields of `self` are free to use. Functions of the script are found through `self`, as in `self:take_damage(10)`.

`contact` is a table: `sensor` (bool), and for contacts between two colliders that are not sensors, at the begin, `x`, `y` (world position) and `normal_x`, `normal_y`. The normal points from `other` to this entity: standing on the ground gives `normal_y = -1`. In 3D scenes there are also `z`, `normal_z` and `speed`, the metres per second at which they met; y points up there, so standing on the ground gives `normal_y = 1`.

`other` is the entity with the collider, and callbacks go to the scripts of the two entities with colliders. If the collider of a body is on a child, the script for its contacts belongs on that child.

## maze

| Function | Returns | Notes |
|---|---|---|
| `maze.spawn(prefab, options?)` | entity | see below |
| `maze.create(definition)` | entity | an entity in scene file form, for example `{ name = "bar", components = { Transform = {}, Shape = { size = {32, 4} } } }`. Keys: `name`, `tags`, `prefab`, `components`, `id`, `parent`, `overrides` |
| `maze.find(name)` | entity or `nil` | the first with this name |
| `maze.find_all(tag)` | list of entities | empty when there are none |
| `maze.quit()` | | ends the program after this frame |
| `maze.state` | table | a free table that survives scene changes, for score, inventory and the like |

`options` of `maze.spawn`, all optional: `x`, `y`, `rotation`, `velocity_x`, `velocity_y`, `name`, `tags` (list), `properties` (table, merged with the prefab's script properties), `components` (table by component name, replaces single fields), `id`, `parent` and `overrides`. In 3D scenes the numbers are `x`, `y`, `z`, `rotation_x`, `rotation_y`, `rotation_z`, `velocity_x`, `velocity_y` and `velocity_z`. An unknown key is an error.

- `parent` is an entity, or the `id` of one as in a scene file, such as `"robot1/head"`. The position is then relative to it.
- `id` gives the entity a name that `parent` can use. No living entity may have it already.
- `overrides` changes the parts of a prefab: a table by the path of the part, with `name`, `tags` and `components`, or `false` to leave the part out.

```lua
local robot = maze.spawn("prefabs/robot", { x = 5, overrides = {
    head = { components = { PointLight = { intensity = 5 } } },
    ["arm/finger"] = false,
} })
maze.create({ name = "hat", parent = robot:find("head"), components = { Transform = { position = {0, 0.3, 0} } } })
```

Once `destroy` was called on an entity, `find`, `find_all` and physics queries no longer return it, and its script gets no more callbacks.

The new entity, its parts and their script instances exist at once, so `maze.spawn(...):script().owner = self.entity` works. `on_start` follows in the next step.

## Entities

Call with a colon: `entity:destroy()`. Handles can be compared with `==` and used as table keys. Every function except `valid` raises an error if the entity is not valid.

| Function | Returns | Notes |
|---|---|---|
| `valid()` | bool | false as soon as `destroy` was called |
| `destroy()` | | runs `on_destroy`, also of everything below it; they disappear before the next physics step or at the end of this step. Calling it again on the same handle from `on_destroy` is ignored |
| `name()` | string | `""` when it has none |
| `set_name(name)` | | |
| `has_tag(tag)` | bool | |
| `add_tag(tag)`, `remove_tag(tag)` | | |
| `position()` | x, y | relative to the parent, if there is one. So are the next six |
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
| `parent()` | entity or `nil` | |
| `set_parent(parent, keep_world?)` | | `nil`: no parent. The entity stays where it is in the world; with `false` as second argument it keeps its numbers, now relative to the new parent. A circle is an error |
| `children()` | list of entities | directly below it |
| `find(name)` | entity or `nil` | the nearest one anywhere below it with this name. If there is none, the part of its prefab with this `id`, such as `"arm/hand"` |
| `world_position()`, `world_scale()` | x, y | in the world, whatever the parent |
| `world_rotation()` | degrees | |
| `set_world_position(x, y)` | | |
| `set_world_rotation(degrees)` | | |
| `script()` | table or `nil` | the entity's script instance, the `self` of its functions |
| `call(name, ...)` | what the function returns | calls a function of the entity's script; does nothing and returns `nil` if there is no script or no such function |

`play`, `velocity` and the other functions for physics and animation do more in 3D: see [entities in 3D](#entities-in-3d).

`destroy` calls `on_destroy` of the entity first and then of its children, each after its parent. What a script moves to another parent in its `on_destroy` stays alive:

```lua
function Knight:on_destroy()
    self.entity:find("sword"):set_parent(nil)   -- drops it
end
```

In `get`, `set`, `add` and `maze.create`, field values have the JSON form as Lua tables: `entity:set("Sprite", { color = {255, 0, 0}, flip_x = true })`.

## maze.input

Actions and axes are defined in `project.json`.

| Function | Returns | Notes |
|---|---|---|
| `down(action)` | bool | is held |
| `pressed(action)` | bool | went down in this step |
| `released(action)` | bool | went up in this step |
| `axis(axis)` | -1 to 1 | |
| `mouse()` | x, y | world position. In 3D scenes the same as `mouse_screen` |
| `mouse_screen()` | x, y | screen units |
| `wheel()` | number | steps scrolled in this step, up is positive |
| `mouse_motion()` | x, y | movement in this step in counts of the mouse, about one per pixel; y points down |
| `capture_mouse(captured)` | | `true` hides the pointer and keeps it in the window, so that `mouse_motion` has no limit. `mouse` stands still |
| `mouse_captured()` | bool | |
| `gamepad_connected()` | bool | |

The mouse is free again when the window loses the focus or the game ends. A game captures it again, best with a click, so that the player decides:

```lua
if maze.input.pressed("look") then maze.input.capture_mouse(true) end
if maze.input.pressed("menu") then maze.input.capture_mouse(false) end
```

## maze.physics

In 3D scenes these functions have other arguments: see [physics in 3D](#physics-in-3d).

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
| `play(sound, options?)` | voice | options: `volume` (1), `pitch` (1), `loop` (false). Very low pitches are raised to a minimum between 0.02 and 0.1, depending on the file. In 3D scenes also `x`, `y`, `z`, `min_distance` (1) and `max_distance` (50) |
| `set_position(voice, x, y, z)` | | 3D only |
| `stop(voice)` | | |
| `set_volume(voice, volume)` | | |
| `set_pitch(voice, pitch)` | | while the sound plays, for example for an engine. Limits as in `play` |
| `playing(voice)` | bool | |
| `level(voice)` | 0 to 1 | how loud the recording is at this moment: 1 is its loudest one. For lights, meters and mouths. Volume and distance do not count. It comes from the file and the time of the game, so it is the same in every recorded run. 0 when the voice has ended |
| `play_music(sound, options?)` | | options: `volume` (1), `fade` (0 seconds), `loop` (true). Continues across scenes |
| `stop_music(fade?)` | | |
| `set_master_volume(volume)`, `set_sfx_volume(volume)`, `set_music_volume(volume)` | | 0 to 1 |

In a 3D scene, a sound with `x`, `y` and `z` is heard from that place by the active camera: louder on one side, and quieter with the distance. Up to `min_distance` metres it has its full volume, at twice that distance half of it, and from `max_distance` on it is silent. An [`AudioSource`](components.md#audiosource) with a `SpatialSound` on the same entity follows the entity:

```lua
local x, y, z = self.entity:world_position()
maze.audio.play("sounds/explosion", { x = x, y = y, z = z, min_distance = 5, max_distance = 200 })
```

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
| `to_world(x, y)` | x, y | 2D only: from screen units |
| `to_screen(x, y)` | x, y | from world units. In 3D `to_screen(x, y, z)`, and `nil` for a point behind the camera |
| `to_ray(x, y)` | x, y, z, dx, dy, dz | 3D only: where the line through this point of the screen starts, and its direction with length 1. `nil` without a camera |
| `bounds()` | x, y, width, height | 2D only: the visible part of the world |
| `screen_size()` | width, height | the size of the screen in units. It is that of the project, and only with [`"fit": "expand"`](architecture.md#window-shapes) can it be larger and change while the game runs |

They use the camera as it was after the last step. What is under the mouse in a 3D scene:

```lua
local x, y, z, dx, dy, dz = maze.camera.to_ray(maze.input.mouse_screen())
local hit = maze.physics.raycast(x, y, z, x + dx * 100, y + dy * 100, z + dz * 100)
```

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

The engine sends three events itself, at the start of a step and also while the game is paused:

| Event | When |
|---|---|
| `"window:focus_lost"` | the player went to another window. All keys are released then, and `maze.input.capture_mouse` has ended |
| `"window:focus_gained"` | the player came back |
| `"screen:resized"` | `maze.camera.screen_size()` has changed, which happens only with [`"fit": "expand"`](architecture.md#window-shapes). The arguments are the new width and height |

```lua
maze.events.on("window:focus_lost", function() maze.scene.set_paused(true) end)
```

Most things on the screen only need an [`anchor`](components.md#anchor) to look right in every window. A script is for what must cover the whole screen, here a black `Shape` with `"space": "screen"` and the pivot 0, 0:

```lua
function Fade:on_start()
    local function cover(width, height)
        self.entity:set("Shape", { size = { width, height } })
    end
    cover(maze.camera.screen_size())
    maze.events.on("screen:resized", cover, self.entity)
end
```

## maze.window

| Function | Returns | Notes |
|---|---|---|
| `fullscreen()` | bool | does the game fill the screen? The player can change it at any time with Alt+Enter or F11, so ask again whenever a menu shows it |
| `set_fullscreen(on)` | | fills the screen, or goes back to the old size and place. The window changes after the step, `fullscreen()` at once. It stays when the scene changes |
| `focused()` | bool | `false` while the player uses another window. Always `true` in tests and replays |

Call `set_fullscreen` when the player chooses it in a menu, or when a saved game has such a choice. Without a choice leave it alone, because the project and the options of `maze_player` give the first value. In the editor the function only changes the value, not the window.

Vertical sync belongs to the [graphics settings](#graphics-settings) of 3D projects: `maze.graphics.set({ vsync = false })`. `maze.graphics.get().vsync` is `nil` until something has set it, and that means on.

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
| `maze.math.approach(value, target, step)` | number | `value` moved towards `target` by at most `step` |
| `maze.math.approach_angle(value, target, step)` | degrees | the same by the shorter way round |
| `maze.math.lerp_angle(a, b, t)` | degrees | the same as `lerp`, by the shorter way round |
| `maze.math.damp(a, b, rate, dt)` | number | moves a towards b, fast at first and then slower. A `rate` of 10 covers most of the way in 0.2 seconds. The same with every length of a step |
| `maze.log.debug(...)`, `info(...)`, `warn(...)`, `error(...)` | | arguments are joined with spaces; bytes that are not UTF-8 are shown as `�`. `print` is the same as `info` |
| `maze.debug.show_colliders(show)` | | |
| `maze.debug.colliders_shown()` | bool | |

More functions for vectors and rotations are in [maths in 3D](#maths-in-3d).

## 3D scenes

A scene is 3D when its file says `"dimension": "3d"`. x points right, y **up**, and forward is **-z**. Lengths are metres. Angles are degrees, counter-clockwise when you look against the axis: a positive turn about y goes to the left.

| Functions | In a 3D scene |
|---|---|
| `position`, `set_position`, `teleport`, `scale`, `set_scale`, `world_position` and so on | three numbers. A missing one is an error |
| `rotation`, `set_rotation`, `world_rotation`, `set_world_rotation` | three angles x, y, z as in `Transform`: first roll about z, then pitch about x, then yaw about y |
| `velocity`, `set_velocity`, `apply_impulse`, `apply_force`, `mass` | three numbers, for `RigidBody3D` and `CharacterController3D` |
| `maze.physics` | other arguments, see below |
| `maze.math.length`, `distance`, `normalize` | in every scene of a 3D **project**: two or three numbers per vector |
| `maze.camera.to_world`, `bounds`, `maze.physics.overlap_circle` | an error that names the function to use |

`Sprite`, `Shape` and `Text` are placed in screen units there. They have three numbers too: `set_position(x, y, 0)`. In a 2D scene, further numbers are ignored, and functions that are only for 3D scenes raise an error.

`self.entity:set_position(other:position())` works in both kinds of scene.

### Entities in 3D

| Function | Returns | Notes |
|---|---|---|
| `forward()`, `right()`, `up()` | x, y, z | direction in the world, length 1 |
| `look_at(x, y, z, max_degrees?)` | degrees left | turns forward to a place in the world, without tilting to the side. With `max_degrees` at most so far: call it in each step for a smooth turn. 0: it looks there |
| `face(x, y, z, max_degrees?)` | degrees left | the same for a direction. 0, 0, 0 changes nothing |
| `turn(x, y, z, degrees)` | | turns about an axis of the world: `turn(0, 1, 0, 90 * dt)` |
| `turn_local(x, y, z, degrees)` | | turns about an axis of the entity |
| `to_world(x, y, z)` | x, y, z | the place in the world of a point relative to the entity |
| `to_local(x, y, z)` | x, y, z | the opposite |
| `apply_impulse(x, y, z, point_x?, point_y?, point_z?)` | | newton seconds; at a point in the world it also turns the body |
| `apply_torque(x, y, z)` | | newton metres, for this step; needs a `RigidBody3D`, like the next two |
| `angular_velocity()` | x, y, z | degrees per second |
| `set_angular_velocity(x, y, z)` | | |
| `on_ground()` | bool | needs a `CharacterController3D`: did it stand on something after the last step? |

Three angles are good for reading and for cameras. To turn step by step, use `turn`, `look_at` or `face`, not additions to all three angles.

A turret that turns to its target, and shoots when it looks there:

```lua
function Turret:on_update(dt)
    local target = maze.find("player")
    if not target then return end
    local x, y, z = target:world_position()
    if self.entity:look_at(x, y, z, 90 * dt) < 1 and maze.input.pressed("fire") then
        local mx, my, mz = self.entity:to_world(0, 0, -1.5)
        local fx, fy, fz = self.entity:forward()
        maze.spawn("prefabs/shell", { x = mx, y = my, z = mz,
            velocity_x = fx * 40, velocity_y = fy * 40, velocity_z = fz * 40 })
    end
end
```

A `CharacterController3D` walks with `set_velocity`. Keep its y, which gravity changes, and set y only to jump:

```lua
local _, y = self.entity:velocity()
if self.entity:on_ground() and maze.input.pressed("jump") then y = 5 end
self.entity:set_velocity(x * 4, y, z * 4)
```

### Animation in 3D

For entities with an [`Animator`](components.md#animator). If the entity has a `SpriteAnimation`, `play` is that of 2D.

| Function | Returns | Notes |
|---|---|---|
| `play(animation, options?)` | | does nothing if it already plays, except setting the options. One that reached its end starts again. Options: `loop` (true), `hold` (true; false: without `loop`, gives the body back at the end), `speed` (1), `blend_with` (list, empty), `fade` (seconds to change over; default: `blend_seconds` of the component), `restart` (false). `true` instead of the table is the same as `restart = true` |
| `set_blend(blend)` | | place in `blend_with`: 0 is the animation itself, 1 the first of the list |
| `play_overlay(animation, options?)` | | plays it on top for a part of the body. Options: `node` (default: `overlay_node` of the component), `loop` (false), `speed`, `fade`, `restart` |
| `stop_overlay()` | | |
| `animation_length(animation)` | seconds or `nil` | at speed 1. `nil` if the model is not loaded or has no such animation |
| `node_position(node)` | x, y, z or `nil` | place of a node of the model in the world after the last step. `nil` if the model is not loaded or has no such node |
| `node_rotation(node)` | x, y, z or `nil` | |
| `attach(parent, node, options?)` | | puts this entity into the hand of another one: makes `parent` its parent and lets it follow the node with a [`NodeAttachment`](components.md). Options: `x`, `y`, `z`, `rotation_x`, `rotation_y`, `rotation_z`, relative to the node |
| `detach()` | | lets go: no parent, and it stays where it is |

An option that is left out has its default, not the value from the last `play`. An animation that the model does not have is an error.

```lua
function Soldier:on_update()
    if maze.input.pressed("attack") then self.entity:play_overlay("attack", { node = "spine" }) end
end

function Soldier:on_animation_event(name)
    if name ~= "hit" then return end
    local x, y, z = self.entity:node_position("hand")
    for _, other in ipairs(maze.physics.overlap_sphere(x, y, z, 0.5, { layers = { "enemy" } })) do
        other:call("take_damage", 10)
    end
end

function Soldier:on_animation_end(animation)
    if animation == "attack" then self.entity:stop_overlay() end
end
```

### Bodies on top of animations

For entities with an `Animator`. The functions change the components of the same part in [components.md](components.md#bodies-on-top-of-animations), and add them when they are missing. What does not change while the game runs, such as the names of nodes, is best written in the prefab.

| Function | Result | |
|---|---|---|
| `set_stance(name, seconds?)` | | another stance of [`Locomotion`](components.md#locomotion), such as crouching |
| `stance()` | name | |
| `set_movement(x, z)` | | the legs move for this velocity in the world, in metres per second, whatever the entity does. Without arguments, they follow the entity again |
| `stop_animation(seconds?)` | | ends what `play` began: `Locomotion` or the rest pose is shown again |
| `animation_speed(animation)` | speed, direction or `nil` | metres per second and degrees, measured from the feet. `nil` if it does not walk |
| `play_layer(layer, animation, options?)` | | plays it on a layer of [`AnimationLayers`](components.md#animationlayers). Options: `loop` (true), `weight` (1), `speed` (1), `hold` (false), `restart` (false), `fade` (as before) |
| `stop_layer(layer, seconds?)` | | |
| `set_layer_weight(layer, weight)` | | 0 to 1 |
| `hold(hand, options)` | | the hand goes to a place and stays there. Options: `target` (an entity; default: this one), `node` (of its model), `x`, `y`, `z`, `rotation_x`, `rotation_y`, `rotation_z` (relative to them), `world` (false; true: a place in the world, without `target` and `node`), `turn` (true), `pole_x`, `pole_y`, `pole_z` (where the elbow points), `weight` (1), `seconds` (as before) |
| `let_go(hand, seconds?)` | | the arm moves as in the animation again |
| `aim(yaw, pitch, options?)` | | the upper body points there, in degrees from the forward direction of the entity, to the left and up. Call it as often as the direction changes. Options: `weight` (1), `seconds` (as before) |
| `aim_at(x, y, z, options?)` | | the same for a place in the world, as it is now |
| `stop_aiming(seconds?)` | | |
| `watch(target, options?)`, `watch(x, y, z, options?)` | | head and eyes look at an entity and follow it, or at a place. Options: `weight` (1), `seconds` (as before), and for an entity `node`, `x`, `y`, `z` |
| `stop_watching(seconds?)` | | |
| `speak(voice)` | | the mouth follows a voice from `maze.audio.play` until its end. Without an argument it stops |
| `set_expression(shape, weight, seconds?)` | | a shape of [`Face`](components.md#face), 0 to 1, within `seconds` (0.3) |
| `blink()` | | now |

Those for `Locomotion`, `AnimationLayers` and `Face` need the component, because it says what there is. An animation, node, layer, stance or shape that does not exist is an error. Animations, layers, stances, places to hold and to look at may change in every step without harm: people stay close to their animations and never jump into a pose.

```lua
self.rifle:attach(self.entity, "hand_r")
self.entity:hold("hand_l", { target = self.rifle, z = -0.38, rotation_y = 90 })
self.entity:play_layer("upper", "rifle_aim")

function Hero:on_late_update()
    -- The body follows the camera, and the rifle points where it looks.
    self.entity:aim(self.camera_yaw - self.yaw, self.camera_pitch)
end

function Hero:shoot()
    self.entity:play_layer("recoil", "fire", { loop = false, restart = true, fade = 0.04 })
end

function Villager:greet(other)
    self.entity:watch(other, { node = "head" })
    self.entity:set_expression("smile", 0.5)
    self.entity:speak(maze.audio.play("sounds/hello", { x = self.x, y = 1.6, z = self.z }))
end
```

### Particles

Fire and smoke run by themselves. For single bursts, such as sparks, give the [`ParticleEmitter3D`](components.md#particleemitter3d) a `rate` of 0, and change `trigger` for each burst. In a prefab, `burst` alone is enough: it comes when the entity appears.

```lua
-- On an entity with: "ParticleEmitter3D": { "active": true, "rate": 0, "burst": 40, "speed": 4, "blend": "additive" }
function Anvil:on_contact_begin(other, contact)
    if contact.sensor or contact.speed < 2 then return end
    local count = self.entity:get("ParticleEmitter3D", "trigger")
    self.entity:set("ParticleEmitter3D", { trigger = count + 1 })
end
```

### Physics in 3D

`filter` is the same as in 2D.

| Function | Returns | Notes |
|---|---|---|
| `raycast(x1, y1, z1, x2, y2, z2, filter?)` | hit or `nil` | the closest: `entity`, `x`, `y`, `z`, `normal_x`, `normal_y`, `normal_z`, `distance` |
| `sphere_cast(x1, y1, z1, x2, y2, z2, radius, filter?)` | hit or `nil` | moves a ball along the line. `distance` is the way of its centre |
| `overlap_box(x, y, z, width, height, depth, filter?)` | list of entities | x, y, z is the centre. `filter` can also have `rotation_x`, `rotation_y` and `rotation_z` |
| `overlap_sphere(x, y, z, radius, filter?)` | list of entities | |
| `set_gravity(x, y, z)` | | metres per second squared. Stays until changed, also in the next 3D scene |
| `gravity()` | x, y, z | |

The `entity` of a hit is the one with the `Collider3D` or `CharacterController3D`. A ray does not hit what it starts in. The functions see the world as it was after the last physics step.

### Maths in 3D

Nothing here makes tables, so it is fast enough for every step. Rotations are three angles in the order of `Transform`.

| Function | Returns | Notes |
|---|---|---|
| `maze.math.length(x, y, z)`, `distance(x1, y1, z1, x2, y2, z2)`, `normalize(x, y, z)` | | as in 2D |
| `maze.math.dot(x1, y1, z1, x2, y2, z2)` | number | |
| `maze.math.cross(x1, y1, z1, x2, y2, z2)` | x, y, z | |
| `maze.math.rotate(x, y, z, rx, ry, rz)` | x, y, z | the vector, turned by a rotation |
| `maze.math.combine_rotations(ax, ay, az, bx, by, bz)` | x, y, z | a rotation: first b, then a, as for a child b below a parent a |
| `maze.math.slerp(ax, ay, az, bx, by, bz, t)` | x, y, z | a rotation between a and b, on the shortest way |
| `maze.math.look_rotation(x, y, z)` | x, y, z | the rotation that turns forward to this direction |
| `maze.math.axis_rotation(x, y, z, degrees)` | x, y, z | the rotation about this axis |
| `maze.math.yaw_pitch(x, y, z)` | yaw, pitch | of a direction. Yaw 0 is -z, 90 is -x; pitch 90 is up. As a rotation: `pitch, yaw, 0` |
| `maze.math.forward(yaw, pitch)` | x, y, z | the opposite, length 1 |
| `maze.math.orbit(x, y, z, yaw, pitch, distance)` | x, y, z | place of a camera with this yaw and pitch that sees the given place from this distance |
| `maze.math.ground_move(right, forward, yaw)` | x, z | a movement as a camera with this yaw sees it, on the ground. At most 1 long, so that diagonal is not faster |

### Water

For the component [`Water`](components.md#water) in 3D scenes. In a 2D project these functions raise an error.

| Function | Returns | Notes |
|---|---|---|
| `maze.water.height(x, y, z)` | number or `nil` | y of the surface with its waves, straight above or below the place, whatever lies between; `nil` where there is no water. If there are several, the highest |
| `maze.water.at(x, y, z)` | table or `nil` | `height`, `normal_x`, `normal_y`, `normal_z`, and `flow_x`, `flow_z` in metres per second |

The numbers belong to the last step and are the same on every computer. `y` does not matter for the result. A boat that floats and leans with the waves:

```lua
function Boat:on_late_update()
    local x, _, z = self.entity:position()
    local w = maze.water.at(x, 0, z)
    if not w then return end
    self.entity:set("Transform", {
        position = { x, w.height - 0.15, z },
        rotation = { math.deg(w.normal_z), self.properties.yaw, -math.deg(w.normal_x) } })
end
```

A large boat is calmer: take the mean of `height` at its bow, its stern and its sides.

### Graphics settings

For 3D projects, also in the startup script and in 2D scenes. In a 2D project these functions raise an error.

| Function | Returns | Notes |
|---|---|---|
| `maze.graphics.get()` | table | `quality` and all keys that `project.json` or a script has set. The others have the value of the quality |
| `maze.graphics.set(settings)` | | changes the keys in the table and keeps all others, from the next frame on. `quality` is `"low"`, `"medium"`, `"high"` or `"ultra"`; [all keys](architecture.md#graphics-settings). A wrong key or value is an error, and then nothing changes |
| `maze.graphics.reset()` | | back to the settings of `project.json` |

A key that was set on its own keeps its value when the quality changes: after `set({ bloom = 0 })` there is no bloom in any quality. The settings stay when the scene changes and end with the program, so save them.

A pause menu that changes the quality and remembers it. The script is on an entity with a `Text`; the actions are `menu` and `next`:

```lua
-- scripts/options.lua
local Options = { runs_when_paused = true }
local after = { low = "medium", medium = "high", high = "low" }

function Options:show()
    self.entity:set("Text", { visible = maze.scene.paused(),
        text = "Paused\nQuality: " .. maze.graphics.get().quality })
end

function Options:on_start() self:show() end

function Options:on_update()
    if maze.input.pressed("menu") then
        maze.scene.set_paused(not maze.scene.paused())
        self:show()
    elseif maze.scene.paused() and maze.input.pressed("next") then
        maze.graphics.set({ quality = after[maze.graphics.get().quality] })
        maze.save.write("options", { graphics = maze.graphics.get() })
        self:show()
    end
end

return Options
```

```lua
-- scripts/startup.lua
local options = maze.save.read("options")
if options and not pcall(maze.graphics.set, options.graphics) then
    maze.log.warn("the saved graphics settings do not fit this version")
end
```

`pcall` is there because the file can come from another version of the game.

### A third person game

A character that walks where the camera looks, runs, jumps and turns smoothly, and a camera that the mouse moves around it and that does not go through walls. The [3D tutorial](tutorial-3d.md) builds a game like this step by step, without a model file. The scene has three entities:

- `hero` with a `Transform`, a `CharacterController3D` and the first script. It also needs an `id`, for example `"id": "hero"`, so that `body` can name it as its parent
- `body` with `"parent": "hero"`, a `Transform` and a `MeshRenderer`. **A model** has its feet at 0, 0, 0 and needs no more. A model with the animations `idle`, `walk`, `run` and `jump` also gets an `Animator`. **Without a model**, use `"shape": "capsule"`, `"scale": [0.6, 0.9, 0.6]` and `"position": [0, 0.9, 0]`, because the middle of a shape is at its position and the position of a character is between its feet
- `camera` with a `Transform`, a `Camera3D` and the second script

`project.json` needs the actions `jump`, `look` and `menu` and the axes `move_x` and `move_z`, where forward is negative.

```lua
-- scripts/hero.lua
local Hero = { properties = { speed = 5, jump = 5, turn = 540 } }

function Hero:on_start()
    self.body = self.entity:find("body")
    self.camera = maze.find("camera"):script()
end

function Hero:on_update(dt)
    local p, input = self.properties, maze.input
    local x, z = maze.math.ground_move(input.axis("move_x"), -input.axis("move_z"), self.camera.yaw)
    local _, y = self.entity:velocity()
    if self.entity:on_ground() then
        if input.pressed("jump") then
            y = p.jump
            self.body:play("jump", { loop = false })  -- needs an Animator
        else
            self.body:play("idle", { blend_with = { "walk", "run" } })  -- needs an Animator
        end
    end
    self.entity:set_velocity(x * p.speed, y, z * p.speed)
    self.body:face(x, 0, z, p.turn * dt)

    -- The next two lines mix the animations and need an Animator, too.
    self.pace = maze.math.damp(self.pace or 0, maze.math.length(x, z) * 2, 10, dt)
    self.body:set_blend(self.pace)
end

return Hero
```

Without an `Animator`, leave out the lines with `play` and `set_blend`. They would stop the script with an error such as `entity "body" has no Animator`.

```lua
-- scripts/camera.lua
local Camera = { properties = { target = "hero", height = 1.5, distance = 4, speed = 0.15 } }

function Camera:on_start()
    self.yaw, self.pitch = 0, -15
    maze.input.capture_mouse(true)
end

function Camera:on_update()
    if maze.input.pressed("look") then maze.input.capture_mouse(true) end
    if maze.input.pressed("menu") then maze.input.capture_mouse(false) end
    if not maze.input.mouse_captured() then return end
    local x, y = maze.input.mouse_motion()
    self.yaw = self.yaw - x * self.properties.speed
    self.pitch = maze.math.clamp(self.pitch - y * self.properties.speed, -80, 60)
end

function Camera:on_late_update()
    local p, target = self.properties, maze.find(self.properties.target)
    if not target then return end
    local x, y, z = target:world_position()
    y = y + p.height
    local cx, cy, cz = maze.math.orbit(x, y, z, self.yaw, self.pitch, p.distance)
    local wall = maze.physics.sphere_cast(x, y, z, cx, cy, cz, 0.2, { ignore = target })
    if wall then cx, cy, cz = maze.math.orbit(x, y, z, self.yaw, self.pitch, wall.distance) end
    self.entity:set_position(cx, cy, cz)
    self.entity:set_rotation(self.pitch, self.yaw, 0)
end

return Camera
```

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
