# Components

These are the components that scene and prefab files can use under `components`, and Lua through `entity:get`, `set` and `add`. A field that is left out has the default value. File formats are described in [architecture.md](architecture.md).

| Type | JSON form |
|---|---|
| vec2 | `[x, y]` |
| vec3 | `[x, y, z]`; `[x, y]` leaves z at its default; one number sets only z |
| rect | `[x, y, width, height]` |
| color | `[r, g, b]` or `[r, g, b, a]`, integers from 0 to 255 |
| asset | an asset ID, or `""` for none |
| asset list | a list of asset IDs |

Units in 2D scenes: lengths are world units, which are pixels at zoom 1. y points down. Angles are degrees, clockwise. Times are seconds. With `"space": "screen"`, positions are screen units: 0, 0 is the top left corner and the size is the project's `window.width` and `window.height`, or more with [`"fit": "expand"`](architecture.md#window-shapes).

A *pivot* is the point of the picture that is placed at the entity's position: `[0, 0]` is the top left corner, `[0.5, 0.5]` the centre, `[1, 1]` the bottom right corner.

Draw order: everything in world space, then everything in screen space. Inside each: smaller `layer` first, then smaller position z, then file order.

### Anchor

Only for things with `"space": "screen"` in projects with [`"fit": "expand"`](architecture.md#window-shapes); in others it changes nothing. It needs a scene file of version 2. In Lua, `entity:get("Sprite").anchor` is `nil` while it has its default.

Place a thing for the size in the project, such as 1280 x 720. When the window has another shape, the screen is larger on one side. `anchor` says with which point of the screen the thing moves then:

| `anchor` | Stays with |
|---|---|
| `[0, 0]` (default) | the top left corner |
| `[1, 0]` | the top right corner |
| `[0.5, 0.5]` | the middle: menus, headlines |
| `[0.5, 1]` | the middle of the lower edge: hints, subtitles |

A lantern at `[1186, 46]` with `"anchor": [1, 0]` is 94 units from the right edge in every window. The anchor does not change the size, and it does not count for the entities below: give each thing on a panel the same anchor. Something that covers the whole screen, such as a fade to black, gets its size from a script ([example](lua-api.md#mazeevents)).

## Transform

| Field | Type | Default | Meaning |
|---|---|---|---|
| `position` | vec3 | `[0, 0, 0]` | 2D: z is only used for the draw order inside a layer. 3D: metres |
| `rotation` | vec3 | `[0, 0, 0]` | 2D uses only z: write `"rotation": 90`. 3D: first about z, then x, then y |
| `scale` | vec3 | `[1, 1, 1]` | also scales colliders |

If the entity has a parent, all three are relative to it: see [parents and children](architecture.md#parents-and-children).

## Sprite

| Field | Type | Default | Meaning |
|---|---|---|---|
| `texture` | asset `texture` | `""` | |
| `region` | rect | `[0, 0, 0, 0]` | part of the texture in pixels; zero size: all of it. `SpriteAnimation` sets it |
| `size` | vec2 | `[0, 0]` | zero: the size of the region |
| `pivot` | vec2 | `[0.5, 0.5]` | also the centre of rotation |
| `color` | color | `[255, 255, 255, 255]` | multiplied with the texture |
| `flip_x`, `flip_y` | bool | `false` | |
| `layer` | int | `0` | |
| `visible` | bool | `true` | |
| `space` | `"world"`, `"screen"` | `"world"` | |
| `anchor` | vec2 | `[0, 0]` | for things on the screen, see [anchor](#anchor) |

## SpriteAnimation

Needs a `Sprite` on the same entity.

| Field | Type | Default | Meaning |
|---|---|---|---|
| `animation` | asset `animation` | `""` | |
| `clip` | string | `""` | name of the clip; a change starts it from the beginning |
| `speed` | float | `1` | at least 0 |
| `playing` | bool | `true` | |

## Shape

| Field | Type | Default | Meaning |
|---|---|---|---|
| `shape` | `"rect"`, `"circle"` | `"rect"` | |
| `size` | vec2 | `[32, 32]` | a circle uses the first number as its diameter |
| `pivot` | vec2 | `[0.5, 0.5]` | |
| `color` | color | white | |
| `filled` | bool | `true` | false: outline only |
| `layer`, `visible`, `space`, `anchor` | | as in Sprite | |

## Text

| Field | Type | Default | Meaning |
|---|---|---|---|
| `text` | string | `""` | UTF-8; `\n` starts a new line. All scripts, see below |
| `font` | asset `font` | `""` | without a font, 3D projects use a small one inside the program, with the letters of European languages. In 2D projects such a text is not drawn, as in version 2.0, and the log says so |
| `size` | float | `16` | font height |
| `pivot` | vec2 | `[0, 0]` | |
| `wrap_width` | float | `0` | longest line; 0: no wrapping |
| `direction` | `"auto"`, `"ltr"`, `"rtl"` | `"auto"` | reading direction; auto: from the first letter of each paragraph |
| `align` | `"start"`, `"left"`, `"center"`, `"right"` | `"start"` | place of the lines, see below |
| `color` | color | white | |
| `layer`, `visible`, `space`, `anchor` | | as in Sprite | |

Text can be in any script of Unicode, also mixed: joined letters (Arabic), conjuncts and vowel signs (Bengali, Hindi), right-to-left text (Arabic, Hebrew), and Chinese and Japanese, which wrap between letters. Wrong UTF-8 shows as `�`.

The font must have the letters. One font seldom has them all, so give a font fallbacks in `assets.json`. They are tried in order for each letter:

```json
{ "id": "fonts/main", "type": "font", "path": "fonts/main.ttf", "options": { "fallbacks": ["fonts/bengali", "fonts/arabic"] } },
{ "id": "fonts/bengali", "type": "font", "path": "fonts/bengali.ttf" },
{ "id": "fonts/arabic", "type": "font", "path": "fonts/arabic.ttf" }
```

A letter that no font has shows as `�`, or as `?` if the main font does not have that sign either. The fallbacks of a fallback are not used, and fonts must not name each other in a circle.

`direction` decides the order of the parts of a mixed line, for example the place of a full stop.

`align` places the lines within `wrap_width`, or within the longest line if that is 0. `start` is the left edge for paragraphs read from left to right, and the right edge for paragraphs read from right to left. `pivot` places the whole block. The block is as wide as its longest line, or as `wrap_width` if that is set and a line does not start at the left edge.

Limits:

- Thai, Lao, Khmer and Burmese are written without spaces between words. Lines wrap only at spaces, or anywhere between letters if a word is longer than the line.
- Emoji need a font with plain outlines, such as Noto Emoji, and have the text colour. Colour emoji fonts are not supported.
- There is no vertical text.

## Camera

Only for 2D scenes; 3D scenes have `Camera3D`. The entity's position is the centre of the view. The rotation and scale of its `Transform` are ignored: the view is always upright, and `zoom` sets its size. If several cameras are active, the first one is used. Without a camera, world and screen coordinates are the same.

| Field | Type | Default | Meaning |
|---|---|---|---|
| `active` | bool | `true` | |
| `zoom` | float | `1` | more than 0; 2 shows everything twice as large |
| `follow` | string | `""` | name of the entity to follow |
| `smoothing` | float | `0` | seconds to cover about 63% of the distance; 0: no delay |
| `offset` | vec2 | `[0, 0]` | added to the view, for example to shake it |
| `bounds` | rect | `[0, 0, 0, 0]` | the view stays inside; zero size: no limit. If the view is larger than the bounds, it is centred on them |

## Tilemap

Only for 2D scenes. The entity's position is the top left corner of the map.

| Field | Type | Default | Meaning |
|---|---|---|---|
| `map` | asset `tilemap` | `""` | |
| `layer` | int | `0` | draw layer of all tile layers |
| `visible` | bool | `true` | |
| `collision` | bool | `true` | make static colliders from solid tiles |
| `collision_layer` | string | `"default"` | collision layer of those colliders |

Custom properties in Tiled that the engine reads:

| Where | Property | Meaning |
|---|---|---|
| tile layer | `collision` (bool) | every tile in the layer is solid |
| tile layer | `layer` (int) | added to the component's `layer` for this tile layer |
| tile in a tileset | `solid` (bool) | this tile is solid in any layer |

Object layers are not drawn. Scripts read them with `maze.tilemap.objects`.

Not everything in Tiled is supported:

| In Tiled | What happens |
|---|---|
| animated tiles | the tile does not move |
| drawing offset of a tileset; tint colour and parallax factor of a layer | ignored |
| collision shapes drawn on a tile | ignored; use the property `solid`, which makes the whole tile solid |
| polygon, polyline, ellipse, point and text objects | read like rectangles: position, size, rotation and properties, without the points, the kind of shape or the text |
| image layers, object templates, tilesets that are a collection of images, `.tsx` tilesets | the map does not load; the error says what to do instead |
| infinite maps, maps that are not orthogonal, compressed layers | the same |

## RigidBody

Only for 2D scenes; 3D scenes have `RigidBody3D`. Makes an entity with a `Collider` move by physics. A `Collider` alone is static.

| Field | Type | Default | Meaning |
|---|---|---|---|
| `type` | `"static"`, `"kinematic"`, `"dynamic"` | `"dynamic"` | kinematic bodies move with their velocity, push dynamic ones and are not pushed |
| `velocity` | vec2 | `[0, 0]` | units per second |
| `angular_velocity` | float | `0` | degrees per second |
| `linear_damping`, `angular_damping` | float | `0` | at least 0; slows down over time |
| `gravity_scale` | float | `1` | |
| `fixed_rotation` | bool | `false` | |
| `bullet` | bool | `false` | for small and fast bodies |

A kinematic body does not collide with static or other kinematic bodies. Use a dynamic body with `fixed_rotation` for characters.

## Collider

Only for 2D scenes; 3D scenes have `Collider3D`.

| Field | Type | Default | Meaning |
|---|---|---|---|
| `shape` | `"box"`, `"circle"`, `"capsule"` | `"box"` | |
| `size` | vec2 | `[32, 32]` | circle: the first number is the diameter. capsule: full width and height, upright |
| `offset` | vec2 | `[0, 0]` | centre of the shape relative to the entity |
| `density` | float | `1` | at least 0 |
| `friction` | float | `0.3` | at least 0 |
| `restitution` | float | `0` | 0 to 1; 1 bounces back fully |
| `sensor` | bool | `false` | reports contacts, blocks nothing |
| `layer` | string | `"default"` | collision layer, any name |
| `collides_with` | list of strings | `[]` | layers to collide with; empty: all. Two colliders touch only if each accepts the other |

Sensors detect every collider that is not a sensor. Two sensors do not detect each other.

## AudioSource

| Field | Type | Default | Meaning |
|---|---|---|---|
| `sound` | asset `sound` | `""` | |
| `volume` | float | `1` | 0 to 1 |
| `loop` | bool | `false` | |
| `play_on_start` | bool | `true` | |
| `bus` | `"sfx"`, `"music"` | `"sfx"` | |

The sound stops when the entity is destroyed. For single sounds, use `maze.audio.play`.

## SpatialSound

Only for 3D scenes, next to an `AudioSource`: the sound is heard from the place of the entity, by the active camera. It is louder on one side and quieter with the distance.

| Field | Type | Default | Meaning |
|---|---|---|---|
| `min_distance` | float | `1` | metres, at least 0.01; full volume up to here, and half of it at twice the distance |
| `max_distance` | float | `50` | metres, at least 0.01; silent from here on |

## Script

| Field | Type | Default | Meaning |
|---|---|---|---|
| `script` | asset `script` | `""` | |
| `properties` | object | `{}` | replaces values of the script's `properties` table |

One script per entity. Share code between scripts with `require`.

# Components for 3D scenes

These work only in scenes with `"dimension": "3d"`, in a project with `"dimension": "3d"`. How they are drawn is described in [architecture.md](architecture.md#render3d).

Units: lengths are metres, angles degrees. y points up. *Forward* is the direction of the entity's -z axis; with rotation 0 it points away from a viewer who sees x to the right.

Light: directional light is in lux, point and spot light in candela, as in glTF. 1 candela gives 1 lux at a distance of 1 metre. At `exposure` 0, a white surface that faces a light of about 3 lux is white. So small numbers work without thinking about units; for real values, such as 100000 lux for the sun, use an exposure of about -15. Colours are sRGB.

If several cameras are active or several environments exist, the first one is used.

## Camera3D

Looks forward. To let it follow something, give it a parent.

| Field | Type | Default | Meaning |
|---|---|---|---|
| `active` | bool | `true` | |
| `projection` | `"perspective"`, `"orthographic"` | `"perspective"` | |
| `fov` | float | `60` | 1 to 170; perspective: full vertical angle |
| `height` | float | `10` | more than 0; orthographic: height of what is visible |
| `near` | float | `0.1` | at least 0.001; nothing closer is drawn |
| `far` | float | `1000` | orthographic only: nothing further is drawn. A perspective camera sees infinitely far |

## MeshRenderer

| Field | Type | Default | Meaning |
|---|---|---|---|
| `shape` | `"model"`, `"box"`, `"sphere"`, `"plane"`, `"cylinder"`, `"capsule"` | `"model"` | the others need no file: 1 metre in size, the capsule 2 metres high, the plane faces up |
| `model` | asset `model` | `""` | for the shape `model` |
| `node` | string | `""` | only this node of the model and what is below it; empty: all |
| `materials` | asset list `material` | `[]` | replace the model's materials, in the order of the file; `""` keeps one. Other shapes use the first |
| `color` | color | white | multiplied with the base colour. With an alpha below 255 the object is transparent |
| `visible` | bool | `true` | |
| `cast_shadows`, `receive_shadows` | bool | `true` | |
| `draw_distance` | float | `0` | at least 0; metres. Further away it is not drawn and casts no shadow; 0: no limit |
| `offset` | vec3 | `[0, 0, 0]` | moves the shape or model relative to the entity, along its axes. The scale of the `Transform` multiplies it, as in `Collider3D` |

`offset` lifts a shape whose position is not its middle. A box with `"offset": [0, 0.5, 0]` stands on its position, and a capsule with `"offset": [0, 1, 0]` has its feet there, like a character. What a `NodeAttachment` holds moves along.

## Animator

Plays the animations of the model of the `MeshRenderer` on the same entity. Names are those in the model file; `maze_model_info <file>` lists them.

| Field | Type | Default | Meaning |
|---|---|---|---|
| `animation` | string | `""` | empty: rest pose. A change mixes both for `blend_seconds` |
| `blend_with` | list of strings | `[]` | more animations to mix in, see below |
| `blend` | float | `0` | at least 0; 0: only `animation`, 1: only the first of `blend_with`, 1.5: half of the first and half of the second |
| `speed` | float | `1` | at least 0 |
| `playing` | bool | `true` | false: time stands still |
| `loop` | bool | `true` | false: stays at the end |
| `blend_seconds` | float | `0.2` | at least 0; how long a change of `animation` or `overlay` takes |
| `overlay` | string | `""` | animation on top of the others, for a part of the body |
| `overlay_node` | string | `""` | this node and everything below it; empty: the whole model |
| `overlay_speed` | float | `1` | at least 0 |
| `overlay_loop` | bool | `false` | |

A character that stands, walks and runs, and can wave while it does so:

```json
"Animator": { "animation": "idle", "blend_with": ["walk", "run"], "blend": 0, "overlay_node": "spine" }
```

The script sets `blend` from the speed: 0 when it stands, 1 at walking speed, 2 at running speed. The animations run in step, so their cycles should begin with the same foot. For the wave it sets `overlay` to `"wave"`, and back to `""` when the animation has ended.

## NodeAttachment

Holds the entity at a node of its parent's model, such as a sword in a hand. The entity needs a `Transform` and a parent with a `MeshRenderer`; if the parent has an `Animator`, the entity follows the animation.

| Field | Type | Default | Meaning |
|---|---|---|---|
| `node` | string | `""` | name in the parent's model; empty: not attached |
| `position` | vec3 | `[0, 0, 0]` | relative to the node, along its axes; metres |
| `rotation` | vec3 | `[0, 0, 0]` | relative to the node |
| `scale` | vec3 | `[1, 1, 1]` | the scale of the node itself does not count |

`Transform` is set in each step, so changes of it are lost: change the fields here instead. Entities below this one follow it. To let go, remove the component; `Transform` stays as it was.

To let it touch things, give the entity a `Collider3D`; if the parent has a `RigidBody3D`, also a `RigidBody3D` of the type `"kinematic"`.

## DirectionalLight

Light from far away, such as the sun. It shines forward; the position does not matter.

| Field | Type | Default | Meaning |
|---|---|---|---|
| `color` | color | white | |
| `intensity` | float | `3` | lux, at least 0 |
| `cast_shadows` | bool | `true` | |

## PointLight

| Field | Type | Default | Meaning |
|---|---|---|---|
| `color` | color | white | |
| `intensity` | float | `10` | candela, at least 0 |
| `range` | float | `10` | more than 0; no light beyond |
| `cast_shadows` | bool | `false` | |

## SpotLight

Shines forward in a cone. The fields of `PointLight`, with an `intensity` of `20`, and:

| Field | Type | Default | Meaning |
|---|---|---|---|
| `inner_angle` | float | `20` | 0 to 89; full light inside. From the middle of the cone |
| `outer_angle` | float | `30` | 0.1 to 89; no light outside. If `inner_angle` is larger, it counts as this |

## ParticleEmitter3D

Fire, smoke, sparks, rain, dust: many small pictures that face the camera. They touch nothing, and stand still while the game is paused. The same scene always gives the same particles.

| Field | Type | Default | Meaning |
|---|---|---|---|
| `active` | bool | `true` | false: no new particles; the others live on |
| `rate` | float | `20` | 0 to 20000; new ones per second |
| `burst` | int | `0` | 0 to 20000; so many at once, when the emitter appears and each time `trigger` changes |
| `trigger` | int | `0` | change it from a script for another burst |
| `max_particles` | int | `1000` | 1 to 20000; at the same time |
| `seed` | int | `0` | 0: another one for each entity |
| `local_space` | bool | `false` | true: particles move along with the entity |
| `box` | vec3 | `[0, 0, 0]` | they appear somewhere in a box of this size; turns and scales with the entity |
| `direction` | vec3 | `[0, 1, 0]` | turns with the entity |
| `spread` | float | `20` | 0 to 180; largest angle away from the direction |
| `speed` | float | `1` | metres per second |
| `lifetime` | float | `1` | 0.01 to 120; seconds |
| `speed_random`, `lifetime_random`, `size_random` | float | `0` | 0 to 1; 0.3 gives values from 70 to 100 percent |
| `gravity` | float | `0` | metres per second squared, downwards; negative rises |
| `drag` | float | `0` | at least 0; how fast particles take the speed of the `wind`. About 1 / `drag` seconds |
| `wind` | vec3 | `[0, 0, 0]` | metres per second, in the world. Needs `drag` |
| `size_start`, `size_end` | float | `0.2` | at least 0; metres, at birth and at the end |
| `color_start`, `color_end` | color | white, white with alpha 0 | |
| `fade_in` | float | `0.1` | 0 to 1; part of the life until the full colour |
| `intensity` | float | `1` | at least 0; brightness. Values above 1 glow |
| `spin` | float | `0` | up to so many degrees per second, to both sides |
| `stretch` | float | `0` | at least 0; seconds. A particle is as much longer as it moves in this time: for sparks and rain |
| `texture` | asset `image` | `""` | empty: a soft dot |
| `blend` | `"alpha"`, `"additive"` | `"alpha"` | alpha covers what is behind: smoke, dust. additive adds light: fire, sparks |
| `lit` | bool | `false` | true: the sky and directional lights shine on the particles. Other lights do not |
| `softness` | float | `0.2` | at least 0; metres. Particles fade out in front of things instead of cutting into them |

A burst from a script:

```lua
local sparks = self.entity:get("ParticleEmitter3D")
self.entity:set("ParticleEmitter3D", { trigger = sparks.trigger + 1 })
```

## Environment

Settings of the whole scene. Needs no `Transform`.

| Field | Type | Default | Meaning |
|---|---|---|---|
| `sky` | `"color"`, `"gradient"`, `"texture"` | `"gradient"` | |
| `sky_color` | color | `[44, 112, 216]` | everywhere, or above in a gradient |
| `horizon_color`, `ground_color` | color | `[190, 220, 250]`, `[170, 196, 220]` | gradient: at eye level and below |
| `sky_texture` | asset `image` | `""` | a picture of 360 by 180 degrees |
| `sky_rotation` | float | `0` | turns the texture about y. The middle of the picture is forward, -z |
| `sky_intensity` | float | `1` | at least 0; brightness of the sky and of its light |
| `ambient_color` | color | white | multiplied with the light that the sky gives from all sides |
| `ambient_intensity` | float | `1` | at least 0 |
| `fog_color` | color | `[190, 220, 250]` | as bright as a sky of this colour: also multiplied with `sky_intensity`. Fog covers the sky at the horizon, and less above |
| `fog_density` | float | `0` | at least 0, per metre; 0: no fog |
| `fog_start` | float | `0` | at least 0; no fog up to this distance |
| `exposure` | float | `0` | -24 to 24; +1 is twice as bright |
| `tone_mapping` | `"none"`, `"aces"`, `"agx"` | `"aces"` | how bright light is fitted into the colours of a screen |

## RigidBody3D

Moves the entity by physics. Its form is that of the `Collider3D` on the same entity and of all entities below it, up to the next `RigidBody3D`. Without any `Collider3D` nothing happens. A `Collider3D` that belongs to no `RigidBody3D` is static.

| Field | Type | Default | Meaning |
|---|---|---|---|
| `type` | `"static"`, `"kinematic"`, `"dynamic"` | `"dynamic"` | kinematic bodies move with their velocity, push dynamic ones and are not pushed |
| `mass` | float | `0` | kilograms; 0: from the size and `density` of the colliders |
| `velocity` | vec3 | `[0, 0, 0]` | metres per second, in the world |
| `angular_velocity` | vec3 | `[0, 0, 0]` | degrees per second about the axes of the world |
| `linear_damping`, `angular_damping` | float | `0`, `0.05` | at least 0; slows down over time |
| `gravity_scale` | float | `1` | |
| `lock_rotation_x`, `lock_rotation_y`, `lock_rotation_z` | bool | `false` | does not turn about this axis of the world |
| `continuous` | bool | `false` | for small and fast bodies, which could pass through others |

A kinematic body does not collide with static or other kinematic bodies. Move it with `velocity`: when a script sets its position instead, that is a teleport, and it does not take along what stands on it.

## Collider3D

| Field | Type | Default | Meaning |
|---|---|---|---|
| `shape` | `"box"`, `"sphere"`, `"capsule"`, `"cylinder"`, `"convex"`, `"mesh"` | `"box"` | the last two take their form from `model` |
| `size` | vec3 | `[1, 1, 1]` | full size. sphere: the first number is the diameter. capsule, cylinder: the first is the diameter, the second the whole height; upright. Not used by convex and mesh |
| `offset` | vec3 | `[0, 0, 0]` | centre of the shape relative to the entity |
| `model` | asset `model` | `""` | for convex and mesh |
| `node` | string | `""` | only this node of the model and what is below it; empty: all |
| `density` | float | `1000` | at least 0; kilograms per cubic metre. Water has 1000, wood about 600 |
| `friction` | float | `0.5` | at least 0 |
| `restitution` | float | `0` | 0 to 1; 1 bounces back fully |
| `sensor` | bool | `false` | reports contacts, blocks nothing |
| `layer` | string | `"default"` | collision layer, any name; at most 64 in a game |
| `collides_with` | list of strings | `[]` | layers to collide with; empty: all. Two colliders touch only if each accepts the other |

- `convex` is the tightest form around the model without dents, with at most 256 corners. It is fast and works for all bodies.
- `mesh` is every triangle of the model, for levels. It has only a front side for bodies, and no inside: something completely inside it does not touch it. It is for static and kinematic bodies; a dynamic body uses the convex form instead, with a warning. A sensor does the same, without one.
- The scale of the `Transform` multiplies `size` and `offset`. A sphere uses the x of the scale, capsule and cylinder x and y.

Sensors detect every collider that is not a sensor, and characters. They do not detect each other, nor the body or character that they are below.

## CharacterController3D

A person or animal that a script moves: an upright capsule that walks on slopes and steps, goes with moving platforms and slides along walls. The position of the entity is the point between its feet. Its rotation does not matter. Do not put a `RigidBody3D` or `Collider3D` on the same entity.

| Field | Type | Default | Meaning |
|---|---|---|---|
| `radius` | float | `0.3` | at least 0.01 metres |
| `height` | float | `1.8` | whole height in metres. When it grows, it does so only when there is room |
| `max_slope` | float | `50` | 0 to 89 degrees; on steeper ground it slides down |
| `step_height` | float | `0.3` | at least 0; walks up steps of this height |
| `gravity_scale` | float | `1` | |
| `mass` | float | `70` | kilograms; presses on what it stands on |
| `push_force` | float | `300` | newton, against dynamic bodies in its way; 0: pushes nothing |
| `layer`, `collides_with` | | as in Collider3D | |
| `velocity` | vec3 | `[0, 0, 0]` | metres per second, see below |

Set x and z of `velocity` to walk and leave y alone. Physics adds gravity to y while the character is in the air; on the ground y is 0. To jump, set y to more than 0. After each step, `velocity` is what was left of it, for example 0 when it walked against a wall. It is relative to the ground: on a moving platform, 0 means that it stands on it. After a jump from a platform, the speed of the platform is kept in the air.

The result `on_ground` is not a field of the file. Colliders without `RigidBody3D` below a character, such as a shield, do not block it. Gravity works only along y for characters.
