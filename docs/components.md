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

Units in 2D scenes: lengths are world units, which are pixels at zoom 1. y points down. Angles are degrees, clockwise. Times are seconds. With `"space": "screen"`, positions are screen units: 0, 0 is the top left corner and the size is the project's `window.width` and `window.height`.

A *pivot* is the point of the picture that is placed at the entity's position: `[0, 0]` is the top left corner, `[0.5, 0.5]` the centre, `[1, 1]` the bottom right corner.

Draw order: everything in world space, then everything in screen space. Inside each: smaller `layer` first, then smaller position z, then file order.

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
| `text` | string | `""` | UTF-8; `\n` starts a new line. All scripts, see below |
| `font` | asset `font` | `""` | |
| `size` | float | `16` | font height |
| `pivot` | vec2 | `[0, 0]` | |
| `wrap_width` | float | `0` | longest line; 0: no wrapping |
| `direction` | `"auto"`, `"ltr"`, `"rtl"` | `"auto"` | reading direction; auto: from the first letter of each paragraph |
| `align` | `"start"`, `"left"`, `"center"`, `"right"` | `"start"` | place of the lines, see below |
| `color` | color | white | |
| `layer`, `visible`, `space` | | as in Sprite | |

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

# Components for 3D scenes

These work only in scenes with `"dimension": "3d"`, in a project with `"dimension": "3d"`. The formats and the camera are done; the renderer that draws them is not part of this version yet.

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
| `color` | color | white | multiplied with the base colour |
| `visible` | bool | `true` | |
| `cast_shadows`, `receive_shadows` | bool | `true` | |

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

## Environment

Settings of the whole scene. Needs no `Transform`.

| Field | Type | Default | Meaning |
|---|---|---|---|
| `sky` | `"color"`, `"gradient"`, `"texture"` | `"gradient"` | |
| `sky_color` | color | `[110, 160, 220]` | everywhere, or above in a gradient |
| `horizon_color`, `ground_color` | color | `[200, 215, 230]`, `[90, 85, 80]` | gradient: at eye level and below |
| `sky_texture` | asset `image` | `""` | a picture of 360 by 180 degrees |
| `sky_rotation` | float | `0` | turns the texture about y |
| `sky_intensity` | float | `1` | at least 0; brightness of the sky and of its light |
| `ambient_color` | color | white | multiplied with the light that the sky gives from all sides |
| `ambient_intensity` | float | `1` | at least 0 |
| `fog_color` | color | `[200, 215, 230]` | |
| `fog_density` | float | `0` | at least 0, per metre; 0: no fog |
| `fog_start` | float | `0` | at least 0; no fog up to this distance |
| `exposure` | float | `0` | -24 to 24; +1 is twice as bright |
| `tone_mapping` | `"none"`, `"aces"`, `"agx"` | `"aces"` | how bright light is fitted into the colours of a screen |
