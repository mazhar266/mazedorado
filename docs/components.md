# Components

These are the components that scene and prefab files can use under `components`, and Lua through `entity:get`, `set` and `add`. A field that is left out has the default value. File formats are described in [architecture.md](architecture.md).

| Type | JSON form |
|---|---|
| vec2 | `[x, y]` |
| vec3 | `[x, y, z]`; `[x, y]` leaves z at its default; one number sets only z |
| rect | `[x, y, width, height]` |
| color | `[r, g, b]` or `[r, g, b, a]`, integers from 0 to 255 |
| asset | an asset ID, or `""` for none |

Units: lengths are world units, which are pixels at zoom 1. y points down. Angles are degrees, clockwise. Times are seconds. With `"space": "screen"`, positions are screen units: 0, 0 is the top left corner and the size is the project's `window.width` and `window.height`.

A *pivot* is the point of the picture that is placed at the entity's position: `[0, 0]` is the top left corner, `[0.5, 0.5]` the centre, `[1, 1]` the bottom right corner.

Draw order: everything in world space, then everything in screen space. Inside each: smaller `layer` first, then smaller position z, then file order.

## Transform

| Field | Type | Default | Meaning |
|---|---|---|---|
| `position` | vec3 | `[0, 0, 0]` | z is only used for the draw order inside a layer |
| `rotation` | vec3 | `[0, 0, 0]` | 2D uses only z: write `"rotation": 90` |
| `scale` | vec3 | `[1, 1, 1]` | also scales colliders |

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
| `layer`, `visible`, `space` | | as in Sprite | |

## Text

| Field | Type | Default | Meaning |
|---|---|---|---|
| `text` | string | `""` | UTF-8; `\n` starts a new line. See the limit below |
| `font` | asset `font` | `""` | |
| `size` | float | `16` | font height |
| `pivot` | vec2 | `[0, 0]` | |
| `wrap_width` | float | `0` | longest line; 0: no wrapping |
| `color` | color | white | |
| `layer`, `visible`, `space` | | as in Sprite | |

Text is drawn letter by letter, from left to right, without *shaping*. That is enough for scripts such as Latin, Greek and Cyrillic. Bengali, Arabic, Hindi and other scripts whose letters join, change shape or change order, or that run from right to left, are not shown correctly, even with a font that contains them.

## Camera

The entity's position is the centre of the view. The rotation and scale of its `Transform` are ignored: the view is always upright, and `zoom` sets its size. If several cameras are active, the first one is used. Without a camera, world and screen coordinates are the same.

| Field | Type | Default | Meaning |
|---|---|---|---|
| `active` | bool | `true` | |
| `zoom` | float | `1` | more than 0; 2 shows everything twice as large |
| `follow` | string | `""` | name of the entity to follow |
| `smoothing` | float | `0` | seconds to cover about 63% of the distance; 0: no delay |
| `offset` | vec2 | `[0, 0]` | added to the view, for example to shake it |
| `bounds` | rect | `[0, 0, 0, 0]` | the view stays inside; zero size: no limit. If the view is larger than the bounds, it is centred on them |

## Tilemap

The entity's position is the top left corner of the map.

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

Makes an entity with a `Collider` move by physics. A `Collider` alone is static.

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

## Script

| Field | Type | Default | Meaning |
|---|---|---|---|
| `script` | asset `script` | `""` | |
| `properties` | object | `{}` | replaces values of the script's `properties` table |

One script per entity. Share code between scripts with `require`.
