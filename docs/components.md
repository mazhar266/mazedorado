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
| `focus_distance` | float | `0` | at least 0; metres. What is nearer or further is blurred, as by a real lens; 0: everything is sharp |
| `f_stop` | float | `2.8` | 0.05 to 64; smaller blurs more. The size of the blur follows from `fov` and a film of 24 mm height, so a wide angle blurs little: values below 1, which no real lens has, make up for that |
| `motion_blur` | float | `0` | 0 to 1: part of the time of a picture that the shutter is open. 0.5 looks like film |

`focus_distance` and `motion_blur` also need the [graphics settings](architecture.md#graphics-settings) `depth_of_field` and `motion_blur`, which are on in most qualities. They are for films, and for looking along a sight. To keep a person sharp, set `focus_distance` in every step to the distance between the camera and the face.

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
| `fade_distance` | float | `0` | at least 0; metres. Dissolves over this distance before `draw_distance`, instead of disappearing at once. Not for materials of the kind `ground` |
| `lod_models` | asset list `model` | `[]` | up to three other models for the distance, for example a tree as crossed cards. They use the same `materials` |
| `lod_distances` | vec3 | `[0, 0, 0]` | metres from which each of `lod_models` is drawn, rising; 0: not used. Over the last tenth of the way one dissolves into the next |
| `wetness` | float | `0` | 0 to 1: at least so wet, whatever the [weather](#weather), such as clothes after a swim |

Models already have simpler versions of their meshes for the distance, made when they are loaded. `lod_models` is for what cannot be simplified in that way: leaves on cards, or a whole tree as one picture.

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
| `inertial` | bool | `false` | true: a change of animation keeps the movement of the body and glides into the new one within `blend_seconds`, instead of mixing both. Good for people. A script may change the animation in every step: the body stays close to its animations |
| `hold` | bool | `true` | without `loop`: stays at the end. false: `animation` becomes empty at the end, and [Locomotion](#locomotion) or the rest pose is shown again |
| `animations_from` | list of assets `model` | `[]` | models whose animations this one can play, too, see below |
| `detail` | float | `1` | at least 0; how far away the parts below are still calculated, see [Many people](#many-people). 2: twice as far; 0: always, for a scene of a film |

Many characters can share one file with animations: `"animations_from": ["models/people_motion"]`. Joints are matched by name. Rotations count from the rest pose of each skeleton, positions, too, and they are scaled with the size of the skeleton, so people of different height can walk with the same animation. If several models have an animation with the same name, the model's own one counts, then that of the first in the list. `events` belong to the model that has the animation.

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

## Bodies on top of animations

The next components change the pose that the `Animator` of the same entity gives. Each one works alone. Nodes are named as in the model, so any skeleton can be used. The engine reads the rest pose to know what it needs: how high an ankle is above the sole, where a knee points, where a face looks. So in the rest pose, the feet stand flat on y = 0 and the model looks along -z of the entity (option `rotation` of the [manifest](architecture.md#asset-manifest)). Nodes should have the same scale in x, y and z. A name that the model does not have gives one warning in the log.

Fields that are lists of objects, such as `hands`, are written with the keys below; a key that is left out has its default. In Lua, `entity:set` replaces the whole list; the functions in [lua-api.md](lua-api.md#bodies-on-top-of-animations) change one entry. `entity:get` leaves out an empty list.

### Locomotion

Stands, walks and runs in every direction, while `animation` of the `Animator` is empty. It looks at how the entity moves in the world: a script only has to move and turn it.

```json
"Locomotion": {
  "feet": ["foot_l", "foot_r"],
  "stances": [
    { "name": "stand", "idle": "idle", "turn_left": "turn_left", "turn_right": "turn_right",
      "moves": [ { "animation": "walk" }, { "animation": "run" }, { "animation": "walk_back" }, { "animation": "walk_left" }, { "animation": "walk_right" } ] },
    { "name": "crouch", "idle": "crouch", "moves": [ { "animation": "crouch_walk" } ] }
  ]
}
```

| Field | Type | Default | Meaning |
|---|---|---|---|
| `stance` | string | `""` | name of the stance that is shown; empty: the first |
| `stances` | list of objects | `[]` | see below |
| `feet` | list of strings | `[]` | the left and the right foot |
| `response` | float | `0.12` | seconds until the legs have followed a change of the movement |
| `blend_seconds` | float | `0.3` | between two stances, and between standing and walking |
| `min_rate`, `max_rate` | float | `0.7`, `1.4` | how much slower or faster than made an animation may run |
| `step_length` | float, 0.4 to 1.1 | `1` | only with [FootIK](#footik): the length of the steps compared with the animations. At `0.85` they are shorter and follow each other faster |

| Key of `stances` | Meaning |
|---|---|
| `name` | for `entity:set_stance` |
| `idle` | animation while it stands |
| `moves` | one entry for each animation of a walk or run. `animation`: one full cycle on the spot. `speed`: metres per second; 0, the default, reads speed and direction from the feet. `direction`: with a speed, in degrees: 0 forward, 90 to the left, 180 back |
| `turn_left`, `turn_right` | animations that turn on the spot, by any angle. They run as far as the entity turns, and their own turning is taken away. Without them, [FootIK](#footik) makes small steps |

- Between the speeds and directions of `moves`, the nearest ones are mixed. The animations do not have to begin with the same foot: the moments in which each foot carries the body are found from the feet and brought together.
- Changes keep the movement of the body, as with `inertial`, and a walk begins with the foot that fits. Speed, direction and stance may change in every step without harm. Who turns round again and again within a moment stands, or walks to where he gets to.
- The speed is that of the `CharacterController3D` on the entity or above it, relative to the ground, or else the way that the entity made. `entity:set_movement` says it instead.
- With `FootIK`, the steps get shorter when the entity is slower than the animation, uphill, downhill and on stairs. Without it, only the animation gets slower, down to `min_rate`.
- Each foot that comes down gives the event `"step_left"` or `"step_right"` with the name of the animation, for sounds.

### AnimationLayers

Animations on top of `animation` and `overlay`, in the order of the list. First come all layers that replace, then all that add.

```json
"AnimationLayers": { "layers": [
  { "name": "upper", "mask": [ { "node": "spine_01", "weight": 0.4 }, { "node": "spine_02" } ], "model_space": true },
  { "name": "breath", "animation": "breathe", "additive": true, "weight": 0.6 },
  { "name": "recoil", "additive": true }
] }
```

| Key of `layers` | Type | Default | Meaning |
|---|---|---|---|
| `name` | string | `""` | for `entity:play_layer` |
| `animation` | string | `""` | empty: nothing |
| `mask` | list of objects | `[]` | `node` and `weight` (0 to 1, default 1): so much of the layer counts for this node and everything below, until another entry. Empty: the whole model |
| `additive` | bool | `false` | adds the movement of the animation instead of replacing the pose: breathing, recoil, being hit |
| `reference` | string | `""` | for `additive`: the movement counts from the first moment of this animation; empty: from its own first moment |
| `model_space` | bool | `false` | keeps the direction that the nodes have in the model. For a rifle that points forward while the hips swing |
| `weight` | float | `1` | 0 to 1 |
| `speed` | float | `1` | at least 0 |
| `loop` | bool | `true` | |
| `hold` | bool | `false` | without `loop`: stays at the end. Otherwise the layer goes away in time for the end, and `animation` becomes empty |
| `fade` | float | `0.2` | seconds to come, to go, and for a new animation or weight |

### FootIK

Puts the feet on the ground: on slopes, steps and moving platforms. The ground is every collider except the own body and that of other characters.

```json
"FootIK": { "feet": ["foot_l", "foot_r"], "toes": ["ball_l", "ball_r"], "pelvis": "pelvis" }
```

| Field | Type | Default | Meaning |
|---|---|---|---|
| `feet` | list of strings | `[]` | the ankles; at most 8 |
| `toes` | list of strings | `[]` | where the toes begin, one for each foot. Without them a foot has one point on the ground instead of two |
| `knees`, `thighs` | list of strings | `[]` | empty: the parent of the foot, and its parent. Name them if there are more joints between, such as those for twisting |
| `pelvis` | string | `""` | goes down when the ground is low; empty: the parent of the first thigh |
| `weight` | float | `1` | 0 to 1 |
| `on_ground` | bool | `true` | false: the legs move as in the animation, for example in a jump. A `CharacterController3D` on the entity or above it is asked as well |
| `reach` | float | `0.45` | metres; how much higher or lower than the entity the ground may be |
| `max_slope` | float | `40` | 0 to 80; feet are not turned further |
| `plant` | bool | `true` | a foot that stands stays where it is, also when the entity moves faster or slower than the animation |
| `plant_distance` | float | `0.22` | metres; if the animation wants the foot further away, it makes a small step, or slides while the entity walks |
| `plant_angle` | float | `45` | the same for turning on the spot |
| `layers` | list of strings | `[]` | layers of colliders to stand on; empty: all |

The pelvis goes as low as the lower leg needs it. While it walks, the heel of the leg behind goes up first.

Lengths are for an entity with scale 1. Make the entity with the model a child of the one with the `CharacterController3D`: then both move together. A model that a script moves in `on_late_update` is right too, but takes twice as long.

### HandIK

Hands that hold something: the left one the front of a rifle, or a door.

```json
"HandIK": { "hands": [ { "hand": "hand_l", "target": "rifle", "position": [0, 0.02, -0.4], "weight": 1 } ] }
```

| Key of `hands` | Type | Default | Meaning |
|---|---|---|---|
| `hand` | string | `""` | the wrist |
| `elbow`, `shoulder` | string | `""` | empty: the parent of the hand, and its parent |
| `target` | string | `""` | name of an entity: something that belongs to this one first, otherwise any. Empty: this entity |
| `node` | string | `""` | a node of the target's model; empty: the target itself |
| `position`, `rotation` | vec3 | `[0, 0, 0]` | of the hand, relative to the target or its node |
| `world` | bool | `false` | true: `position` and `rotation` are a place in the world |
| `turn` | bool | `true` | the hand gets the rotation, too |
| `pole` | vec3 | `[0, 0, 0]` | where the elbow points, along the axes of the entity; 0: as in the animation |
| `weight` | float | `0` | 0 to 1; 0: the arm moves as in the animation |
| `seconds` | float | `0.2` | to take hold, to let go, and to go from one target to another |

A hand follows what the same body holds with a [`NodeAttachment`](#nodeattachment) in the same step. An arm is never stretched: what is too far away is pointed at.


### Aim

Turns the upper body up, down and to the sides, for example so that a rifle points where the camera looks.

```json
"Aim": { "chain": [ { "node": "spine_01", "share": 0.3 }, { "node": "spine_02", "share": 0.5 }, { "node": "spine_03" } ], "node": "muzzle" }
```

| Field | Type | Default | Meaning |
|---|---|---|---|
| `chain` | list of objects | `[]` | the joints that turn, from the lowest to the highest. `node`; `share` (0 to 1, default 1): the part that it takes of what is still missing, so the last one has 1; `max_yaw` and `max_pitch` (degrees, default 90): how far it turns |
| `node` | string | `""` | a node that points exactly there in the end, whatever the animation does. Empty: the angles are added to the animation |
| `axis` | vec3 | `[0, 0, 0]` | the direction of `node`, along its own axes; 0: the one that is forward in the rest pose |
| `yaw`, `pitch` | float | `0` | degrees from the forward direction of the entity: to the left, and up |
| `max_yaw`, `max_pitch` | float | `80`, `70` | limits for them |
| `weight` | float | `0` | 0 to 1 |
| `seconds` | float | `0.08` | until a new direction is reached |

Additive layers are not aimed away: a recoil still kicks.

### LookAt

A head and eyes that look at something. The eyes are there first, and stay on it while the head follows.

```json
"LookAt": { "chain": [ { "node": "spine_03", "share": 0.15, "max_yaw": 15 }, { "node": "neck", "share": 0.4, "max_yaw": 35 }, { "node": "head", "max_yaw": 50, "max_pitch": 35 } ],
            "eyes": ["eye_l", "eye_r"], "target": "player", "node": "head", "weight": 1 }
```

| Field | Type | Default | Meaning |
|---|---|---|---|
| `chain` | list of objects | `[]` | as for [Aim](#aim); the last node is the head |
| `eyes` | list of strings | `[]` | with them, the head does a smaller part of the way |
| `eye_yaw`, `eye_pitch` | float | `28`, `18` | degrees; the eyes turn at most so far in the head |
| `forward` | vec3 | `[0, 0, -1]` | where the face looks in the rest pose, along the axes of the entity |
| `target` | string | `""` | name of an entity; empty: `position` is a place in the world |
| `node` | string | `""` | of the target's model, such as its head |
| `position` | vec3 | `[0, 0, 0]` | relative to the target or its node, along the axes of the target |
| `weight` | float | `0` | 0 to 1 |
| `seconds` | float | `0.4` | until the head has followed |
| `max_angle` | float | `110` | degrees; what is further behind is not looked at |

### Face

```json
"Face": { "shapes": [ { "name": "blink", "animation": "face_blink" }, { "name": "open", "animation": "face_open" }, { "name": "round", "animation": "face_round" },
                      { "name": "brows", "nodes": [ { "node": "brow_l", "position": [0, 0.004, 0] }, { "node": "brow_r", "position": [0, 0.004, 0] } ] } ],
          "blink": "blink", "mouth": "open", "mouth_narrow": "round", "brows": "brows", "eyes": ["eye_l", "eye_r"] }
```

| Field | Type | Default | Meaning |
|---|---|---|---|
| `shapes` | list of objects | `[]` | `name`; `weight` (0 to 1, default 0); and the pose: `animation`, whose last moment counts as a difference from the rest pose, or `nodes` with `node`, `rotation` and `position` along the axes of the entity in the rest pose, or both. Shapes are added to the pose of the body |
| `blink` | string | `""` | the shape with closed eyes. The eyes blink in an uneven rhythm, and often when `LookAt` gets something new to look at |
| `mouth`, `mouth_narrow` | string | `""` | the shapes with an open mouth and a round one. They follow the voice of `entity:speak` |
| `brows` | string | `""` | the shape with raised brows, moved a little by the voice |
| `look_down` | string | `""` | a shape for the upper lids, while the eyes of `LookAt` look down |
| `eyes` | list of strings | `[]` | for small movements; those of `LookAt` count first |
| `blink_seconds` | float | `4` | between two blinks, on average; 0: never |
| `eye_motion` | float | `1.5` | degrees |
| `voice_gain` | float | `1` | more than 1 opens the mouth further |

### SpringBones

Chains of joints that hang and swing: hair, scarves, straps, bags, skirts.

```json
"SpringBones": {
  "chains": [ { "root": "scarf_1", "stiffness": 0.1 },
              { "root": "skirt_1_1" }, { "root": "skirt_2_1", "linked": true }, { "root": "skirt_3_1", "linked": true, "loop": true } ],
  "colliders": [ { "node": "thigh_l", "to_node": "calf_l", "radius": 0.09 }, { "node": "spine_02", "from": [0, -0.1, 0], "to": [0, 0.2, 0], "radius": 0.14 } ]
}
```

| Key of `chains` | Type | Default | Meaning |
|---|---|---|---|
| `root` | string | `""` | the first joint; it turns, but stays at its place. The chain goes on with the first child of each joint |
| `end` | string | `""` | the last joint; empty: until there is no child |
| `stiffness` | float | `0.1` | 0: hangs freely, 1: as in the animation |
| `damping` | float | `0.15` | 0 to 1; 0: swings for a long time |
| `gravity` | float | `1` | |
| `inertia` | float | `1` | 0 to 1; how much of the movement of the body it feels |
| `wind` | float | `1` | how much of the wind of the scene it feels |
| `radius` | float | `0.02` | metres, against the colliders |
| `max_angle` | float | `90` | degrees from the animation for each joint, compared with the one before it; 180: no limit |
| `tip` | float | `0` | metres beyond the last joint; 0: as long as the bone before |
| `linked` | bool | `false` | joined with the chain before it in the list, as in a cloth |
| `loop` | bool | `false` | of the last of such chains: joined with the first one, too, as in a skirt |

`colliders` are capsules on the body: `node`, `from` and `to` along its axes, or `to_node`, and `radius`. `weight` (default 1) of the component goes from the animation to the springs.

### Many people

What nobody can see is not calculated. The distance is measured from the camera and divided by `detail` of the `Animator`; the nearest entities come first.

| | Up to | At most |
|---|---|---|
| `Face` | 14 m | 10 entities |
| `SpringBones` | 25 m | 16 entities |
| `FootIK` | 35 m | 24 entities |
| a new pose in every step; every third step beyond | 70 m | |

`Aim`, `LookAt` and `HandIK` always work. A part that comes back begins softly from the pose of the animation. With `detail` 0 an entity has everything at every distance and does not count for the others: use it for people who are filmed with a long lens. Without a camera, everything is calculated.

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

## Weather

Rain, wet surfaces and wind of the whole scene. One per scene is used, the one with the lowest entity index; the entity needs nothing else. Without it, the scene is dry, and materials with a wind move in the wind of the defaults.

| Field | Type | Default | Meaning |
|---|---|---|---|
| `wetness` | float | `0` | 0 to 1. Rough materials get darker and smoother, see `porosity` in the [material file](architecture.md#material-file). What has something solid above it stays dry |
| `puddles` | float | `0` | 0 to 1: how full they are. Only level places of materials with `puddles` above 0 hold water |
| `rain` | float | `0` | 0 to 1: rings on puddles and on [`Water`](#water). The drops in the air are a `ParticleEmitter3D` |
| `wind_direction` | float | `0` | degrees about y: where it blows to. 0 is -z, 90 is -x, as an entity turned by it looks |
| `wind_speed` | float | `2` | metres per second, 0 to 100 |
| `wind_gusts` | float | `0.5` | 0 to 1: how much stronger and weaker it gets from place to place. The gusts travel with the wind |
| `gust_size` | float | `15` | metres from one gust to the next |

Scripts may change all fields at any time; nothing jumps. Let `wetness` follow the rain slowly: a street needs a minute to get wet, and much longer to dry.

"Something solid above" is found with a map of the heights around the camera, 96 metres wide, with a pixel every 9 cm. Leaves, people and transparent things do not count.

## PlantBender

Plants with `"wind": "grass"` in their material bend away from it, such as grass from people who walk through it. The 16 closest to the camera count.

| Field | Type | Default | Meaning |
|---|---|---|---|
| `radius` | float | `0.6` | metres around the position of the entity |
| `strength` | float | `1` | 0 to 4 |

## Decal

A picture on top of solid things: tracks of a cart, a stain on a wall, leaves on the ground, a poster. It is thrown along the entity's -y onto everything solid in a box around the entity, so it follows bumps and edges, and gets the same light as they do.

| Field | Type | Default | Meaning |
|---|---|---|---|
| `material` | asset `material` | `""` | any material; the alpha of its base colour says where the picture is and how strong. Its normal map and roughness count, too |
| `size` | vec3 | `[1, 0.5, 1]` | metres of the box: the picture is x wide and z high, with its top towards -z. y is how far it reaches above and below |
| `color` | color | white | multiplied with the base colour, also the alpha |
| `order` | int | `0` | higher ones lie on top |
| `max_angle` | float | `60` | 1 to 90 degrees: steeper surfaces in the box get nothing, so tracks do not run up a wall |
| `draw_distance` | float | `40` | at least 0; metres. Fades out over the last quarter; 0: no limit |
| `visible` | bool | `true` | |

For a wall, turn the entity: with `"rotation": [90, 0, 0]` the picture lies on a wall that faces +z. Keep y small, because people who walk through the box get the picture as well. Decals do not lie on glass and water. Many with the same material and order are one draw call; each one costs what its pixels cost.

## Water

A level surface of water with waves: a pond, a river, a flooded field. The entity's position is its middle, with y as the height without waves, and it turns about y only. There is no shape for the shore: the water ends where the land comes through it, so let the land go on below the surface, with a slope.

```json
"Transform": { "position": [0, -0.4, 0] },
"Water": { "size": [40, 200], "color": [92, 84, 58], "clearness": 0.6, "wave_height": 0.08, "flow": [0, 0.5] }
```

| Field | Type | Default | Meaning |
|---|---|---|---|
| `size` | vec2 | `[50, 50]` | metres along x and z, times the scale of the `Transform` |
| `color` | color | `[58, 74, 56]` | of deep water; mud is brown |
| `clearness` | float | `1.5` | at least 0.01; metres that one sees into it. A muddy river has 0.5, a clear lake 6 |
| `roughness` | float | `0.04` | 0 to 1 |
| `wave_height` | float | `0.1` | 0 to 20; metres between the lowest and the highest place. 0: only ripples, for small water |
| `wave_length` | float | `5` | at least 0.1; metres, of the longest of its six waves |
| `wave_direction` | float | `0` | degrees about y: where the waves run to, as for `wind_direction` |
| `wave_speed` | float | `1` | 0 to 10; 1 is as fast as real waves of this length |
| `ripples` | float | `0.4` | 0 to 1: strength of the small ones |
| `flow` | vec2 | `[0, 0]` | metres per second along x and z of the world, for a river |
| `foam` | float | `0.3` | 0 to 1: along the shore, around things that stand in it, and on high waves |
| `shore` | float | `0.08` | at least 0; metres of depth over which its edge fades in |
| `refraction` | float | `0.5` | 0 to 1: how much the waves move what is seen below |

The waves lie in the world, not on the entity: pieces of water with the same waves fit together without a seam. `maze.water.height` gives the height at a place, for boats; it is the same number on every computer. Water has no collider and stops nothing.

Each `Water` in the picture is one draw call, and costs only the pixels that show it. Many small ones, such as rice fields, are no problem.

## WaterDisturber

Makes rings on the water while the entity moves in it: a boat, a swimmer, a duck. They are only to look at, and do not change `maze.water.height`.

| Field | Type | Default | Meaning |
|---|---|---|---|
| `radius` | float | `0.4` | metres; also how far above or below the surface it may be |
| `strength` | float | `1` | 0 to 4 |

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
| `clouds` | float | `0` | 0 to 1: about how much of the sky clouds cover. They lie before the sky, whatever its kind, and the light of the sky follows them. They are made to be seen from the ground: one cannot fly through them, and they cast no shadow |
| `cloud_color`, `cloud_darkness` | color, float | white, `0.5` | clouds in the light, multiplied with `sky_intensity`, and 0 to 1: how dark they are where they are thick. The brightest `DirectionalLight` shines through thin ones; to dim it behind clouds is up to a script |
| `cloud_size`, `cloud_speed` | float | `2000`, `10` | at least 10: metres of the large ones, one kilometre above. Metres per second, with the wind of the `Weather` |
| `ambient_color` | color | white | multiplied with the light that the sky gives from all sides |
| `ambient_intensity` | float | `1` | at least 0 |
| `fog_color` | color | `[190, 220, 250]` | as bright as a sky of this colour: also multiplied with `sky_intensity`. Fog covers the sky at the horizon, and less above |
| `fog_density` | float | `0` | at least 0, per metre; 0: no fog |
| `fog_start` | float | `0` | at least 0; no fog up to this distance |
| `fog_height`, `fog_fade_height` | float | `0`, `0` | the fog is dense up to this height in the world, and thins to a third in so many metres above. 0 for the second: the same at every height |
| `fog_light` | float | `0` | 0 to 20: how much of the sun and the lamps is seen in the fog. 1 is natural for white mist, more makes shafts of light stronger; 0: the fog has only its colour |
| `fog_forward` | float | `0.6` | 0 to 0.95. 0: fog throws light to all sides; near 1: straight on, so that it shines when you look towards the light |
| `fog_noise`, `fog_noise_size` | float | `0`, `12` | 0: even, 1: clouds with holes between them. Size in metres. They move with the wind of the `Weather` |
| `reflections` | float | `0` | 0 to 1. Smooth and wet surfaces mirror what is in the picture. What is outside of it or hidden cannot be mirrored: there they mirror the sky, as they do without this |
| `contact_shadows` | float | `0` | 0 to 2, metres: fine shadows of the sun from things that close, at feet, in grass and thatch, where the shadow maps are too coarse. 0.1 to 0.4 is enough |
| `bounce_light` | float | `0` | 0 to 4; 1 is natural. Surfaces throw light on others nearby, in their colour, and the light of the sky comes from the side that is open. Replaces the plain ambient occlusion by a better one, which does not darken grass and leaves. Any value above 0 does that also in the quality `medium`, where no light is thrown |
| `exposure` | float | `0` | -24 to 24; +1 is twice as bright |
| `auto_exposure` | bool | `false` | follows the brightness of the picture, as an eye does. `exposure` is added to it |
| `auto_exposure_min`, `auto_exposure_max` | float | `-2`, `2` | -24 to 24: how far it may go, in the unit of `exposure` |
| `auto_exposure_speed` | float | `1.5` | 0.01 to 100 per second: at 1, two thirds of the way in one second. A sudden change counts only after 0.4 seconds, so lightning and shots do not make it flicker |
| `tone_mapping` | `"none"`, `"aces"`, `"agx"` | `"aces"` | how bright light is fitted into the colours of a screen |
| `temperature`, `tint` | float | `0`, `0` | -1 to 1: from cold to warm, and from green to magenta |
| `contrast`, `saturation` | float | `1`, `1` | 0 to 2; saturation 0 is gray |
| `lift`, `gamma`, `gain` | vec3 | `[0, 0, 0]`, `[1, 1, 1]`, `[1, 1, 1]` | for red, green and blue: added to the dark parts (0.05 is a lot), brightens the middle, multiplies the bright parts |
| `vignette`, `grain` | float | `0`, `0` | 0 to 1: darker corners, and the grain of film |

The parts `fog_light`, `fog_noise`, `reflections`, `contact_shadows` and `bounce_light` also depend on the [graphics settings](architecture.md#graphics-settings) of the player: a scene asks for them, and the quality decides whether and how finely they are drawn. The colours and the exposure are the same in every quality. All of them can change while the game runs, for example from a script that turns day into night.

## FogVolume

A box of fog that lies somewhere: mist over a pond, dust in a room, smoke above a fire. Needs the graphics setting `volumetric_fog`, so it is not seen in the quality `low`: do not hide anything in it that matters. The 32 closest boxes in the picture count. The box turns and grows with the `Transform`.

| Field | Type | Default | Meaning |
|---|---|---|---|
| `active` | bool | `true` | |
| `size` | vec3 | `[10, 2, 10]` | metres; the entity is in the middle |
| `density` | float | `0.1` | at least 0; as `fog_density`, to which it is added |
| `color` | color | `[190, 220, 250]` | as `fog_color`. The light of lamps and the sun is added with the `fog_light` of the `Environment` |
| `softness` | float | `1` | at least 0; metres in which it fades out at its sides |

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
