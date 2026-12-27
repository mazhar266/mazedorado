# Tutorial: your first 3D game

In this tutorial you make *Firefly Island*. You walk and jump over a small island, push crates, and catch the fireflies that sit in high places. It takes about 45 minutes.

You write everything by hand, in JSON and Lua, and you need no 3D program: the first five steps use only simple forms that are part of the engine. If you have never written a program, do the [2D tutorial](tutorial.md) first. It explains scenes, components and scripts more slowly.

After each step you can run the game, and each step shows something new. If something does not work, see [When something goes wrong](#when-something-goes-wrong).

![The finished game](images/tutorial-3d-8.png)

## Before you start

You need the program `maze_player`, a text editor, and the folder `samples`, from which you copy two models in the last steps.

- **With a package** (from the releases page): unpack it. The programs and `samples` are at the top of the unpacked folder. Make your game there too, and start it with `./maze_player firefly-island`, on Windows with `.\maze_player.exe firefly-island`.
- **Built from source**, as described in the [README](../README.md): work in the folder of the repository. The program is `./build/release/bin/maze_player`, or `./build/debug/bin/maze_player` for a debug build.

In the commands below, `maze_player` stands for the program on your computer. 3D games need a graphics card with a driver for Vulkan 1.2 or Direct3D 12, or a Mac with macOS 13.3 or newer.

## Step 1: an island under the sky

Make a folder named `firefly-island`, and three files in it.

`firefly-island/project.json` describes the game. Two lines are different from a 2D game: `"version": 2` and `"dimension": "3d"`.

```json
{
  "version": 2,
  "dimension": "3d",
  "name": "Firefly Island",
  "id": "firefly-island",
  "start_scene": "scenes/island"
}
```

`firefly-island/assets.json` is the *manifest*. It gives every file of the game a name, its ID. Everywhere else you write the ID, never the path.

```json
{
  "version": 1,
  "assets": [
    { "id": "scenes/island", "type": "scene", "path": "scenes/island.json" }
  ]
}
```

`firefly-island/scenes/island.json` is the *scene*, a list of *entities*. A 3D scene needs a camera and light, or you see nothing.

```json
{
  "version": 2,
  "dimension": "3d",
  "entities": [
    { "name": "environment", "components": {
        "Environment": { "sky_color": [110, 160, 220], "horizon_color": [200, 215, 230], "ground_color": [60, 120, 160], "exposure": 0.4 } } },
    { "name": "sun", "components": {
        "Transform": { "rotation": [-45, 30, 0] },
        "DirectionalLight": {} } },
    { "name": "camera", "components": {
        "Transform": { "position": [0, 5, 18], "rotation": [-12, 0, 0] },
        "Camera3D": {} } },
    { "name": "island", "components": {
        "Transform": { "position": [0, -0.5, 0], "scale": [40, 1, 30] },
        "MeshRenderer": { "shape": "box", "color": [110, 150, 90] } } },
    { "name": "block", "components": {
        "Transform": { "position": [-6, 0.5, -2], "scale": [4, 1, 4] },
        "MeshRenderer": { "shape": "box", "color": [200, 160, 120] } } }
  ]
}
```

Run it:

```
maze_player firefly-island
```

![A flat green island with one block under a blue sky](images/tutorial-3d-1.png)

`Environment` is the sky, which also gives light from all sides: `sky_color` is above, `horizon_color` far away, and `ground_color` is what you see below the horizon: here the sea. `exposure` makes the picture a little brighter, as on a camera. `DirectionalLight` is the sun. `MeshRenderer` draws something: here a box, which is 1 metre in size until `scale` makes it larger.

### Where is what?

- **x** points to the right.
- **y** points **up**. In a 2D game it points down.
- **z** points out of the screen, towards you. *Forward* is therefore **-z**: things with a smaller z are further away.
- The unit is a **metre**.

Why is forward negative? With x to the right and y up, as on paper in school, the third axis comes out of the paper. The model files that the engine reads (glTF) do the same, so nothing has to be converted. Metres make weights, gravity and light behave as you expect: a door is 2 high, a person walks 1.5 per second.

An entity's position is its **middle**. The island is 1 metre thick, so with its middle at y = -0.5 its top is exactly at 0. That makes everything else easy: what stands on the ground has its feet at y = 0.

`rotation` has three angles in degrees: x looks up and down, y turns to the left and right, z tilts to the side. The camera looks 12 degrees down. The sun shines 45 degrees down.

**Try this:** change the sun's rotation to `[-10, 60, 0]` and run the game again. Long shadows, as in the evening. Change it back afterwards.

## Step 2: somebody who walks and jumps

First the keys. An *action* is pressed or not, an *axis* is a number from -1 to 1. Forward is -z, so the key W is on the negative side of `move_z`. Replace `firefly-island/project.json`; the actions `look`, `menu` and `restart` and the axes `look_x` and `look_y` are for the next steps.

```json
{
  "version": 2,
  "dimension": "3d",
  "name": "Firefly Island",
  "id": "firefly-island",
  "start_scene": "scenes/island",
  "input": {
    "actions": {
      "jump": ["key:space", "pad:south"],
      "look": ["mouse:left"],
      "menu": ["key:escape"],
      "restart": ["key:return", "pad:start"]
    },
    "axes": {
      "move_x": { "negative": ["key:a", "key:left"], "positive": ["key:d", "key:right"], "analog": ["pad:left_x"] },
      "move_z": { "negative": ["key:w", "key:up"], "positive": ["key:s", "key:down"], "analog": ["pad:left_y"] },
      "look_x": { "analog": ["pad:right_x"] },
      "look_y": { "analog": ["pad:right_y"] }
    }
  }
}
```

The script for the hero is `firefly-island/scripts/hero.lua`:

```lua
local Hero = { properties = { speed = 5, jump = 6 } }

function Hero:on_update(dt)
    local p = self.properties
    local x = maze.input.axis("move_x")
    local z = maze.input.axis("move_z")
    local _, y = self.entity:velocity()
    if self.entity:on_ground() and maze.input.pressed("jump") then y = p.jump end
    self.entity:set_velocity(x * p.speed, y, z * p.speed)
end

return Hero
```

The engine calls `on_update` 60 times per second. Physics changes y, because gravity pulls the hero down, so the script reads y and gives it back. It changes y only to jump.

Tell the manifest about the script. Add it to the list in `assets.json`, and do not forget the comma after the entry before it:

<!-- append: firefly-island/assets.json -->
```json
{ "id": "scripts/hero", "type": "script", "path": "scripts/hero.lua" }
```

Now the hero. Add these three entities to the end of the list in `scenes/island.json`, again with a comma after the one before:

<!-- append: firefly-island/scenes/island.json -->
```json
{ "name": "hero", "id": "hero", "tags": ["player"], "components": {
    "Transform": { "position": [0, 0, 8] },
    "CharacterController3D": {},
    "Script": { "script": "scripts/hero" } } },
{ "name": "body", "id": "body", "parent": "hero", "components": {
    "Transform": { "position": [0, 0.9, 0], "scale": [0.6, 0.9, 0.6] },
    "MeshRenderer": { "shape": "capsule", "color": [80, 120, 220] } } },
{ "name": "nose", "parent": "body", "components": {
    "Transform": { "position": [0, 0.5, -0.5], "scale": [0.3, 0.2, 0.4] },
    "MeshRenderer": { "shape": "box", "color": [255, 220, 90] } } }
```

`CharacterController3D` moves a person: it walks up slopes and small steps, slides along walls and falls. It is 1.8 metres high and cannot be seen. What you see is `body`, an entity of its own with `hero` as its *parent*. It goes wherever the hero goes, and its position counts from the hero. (`parent` is the `id` of the other entity, not its name: names may appear twice.)

Why two entities? The position of a character is the point between its **feet**, but the position of a shape is its **middle**. So the body is 0.9 metres higher. The nose shows where forward is, and it is a child of the body.

The hero would still fall through the island, because the island is only a picture. Make it solid: replace the line with `MeshRenderer` in `island` with these two.

<!-- replace: firefly-island/scenes/island.json | "color": [110, 150, 90] -->
```json
"MeshRenderer": { "shape": "box", "color": [110, 150, 90] },
"Collider3D": {} } },
```

And the same for `block`:

<!-- replace: firefly-island/scenes/island.json | "color": [200, 160, 120] -->
```json
"MeshRenderer": { "shape": "box", "color": [200, 160, 120] },
"Collider3D": {} } },
```

A `Collider3D` without values is a box of 1 metre, and the `scale` of the entity makes it larger, just like the picture.

Run it. Walk with WASD or the arrow keys, jump with the space bar, and get on the block.

![A blue capsule stands on the block](images/tutorial-3d-2.png)

**Try this:** leave the game running, change `* p.speed` to `* 10` in the script, twice, and save. The running game uses it at once. This is *hot reload*, and it works in 3D as well. Change it back afterwards.

## Step 3: a camera that follows

The camera should stay behind the hero, and the mouse should turn it. Then "forward" must mean "away from the camera", whichever way that is.

`firefly-island/scripts/camera.lua`:

```lua
local Camera = { properties = { height = 1.5, distance = 6, mouse_speed = 0.15, stick_speed = 150 } }

function Camera:on_start()
    self.yaw, self.pitch = 0, -15
end

-- Yaw turns to the left and right, pitch up and down.
function Camera:on_update(dt)
    local p, input = self.properties, maze.input
    if input.pressed("look") then input.capture_mouse(true) end
    if input.pressed("menu") then
        if input.mouse_captured() then input.capture_mouse(false) else maze.quit() end
    end
    if input.mouse_captured() then
        local x, y = input.mouse_motion()
        self.yaw = self.yaw - x * p.mouse_speed
        self.pitch = self.pitch - y * p.mouse_speed
    end
    self.yaw = self.yaw - input.axis("look_x") * p.stick_speed * dt
    self.pitch = self.pitch - input.axis("look_y") * p.stick_speed * dt
    self.pitch = maze.math.clamp(self.pitch, -80, 30)
end

function Camera:on_late_update()
    local p, hero = self.properties, maze.find("hero")
    local x, y, z = hero:position()
    y = y + p.height
    local cx, cy, cz = maze.math.orbit(x, y, z, self.yaw, self.pitch, p.distance)
    local wall = maze.physics.sphere_cast(x, y, z, cx, cy, cz, 0.2, { ignore = hero })
    if wall then cx, cy, cz = maze.math.orbit(x, y, z, self.yaw, self.pitch, wall.distance) end
    self.entity:set_position(cx, cy, cz)
    self.entity:set_rotation(self.pitch, self.yaw, 0)
end

return Camera
```

- `capture_mouse(true)` hides the pointer and keeps it in the window, so you can turn without end. It happens at a click. Escape gives the mouse back, and Escape again ends the game.
- `on_late_update` runs after physics. The camera must move after the hero, or it would always be a little late.
- `maze.math.orbit` gives the place from which a camera with this yaw and pitch sees a point, here 1.5 metres above the feet.
- `sphere_cast` rolls an invisible ball from the hero to the camera. If a wall is in the way, the camera stops in front of it.

Now the hero must ask the camera where forward is, and turn its body to where it walks. Replace `firefly-island/scripts/hero.lua`:

```lua
local Hero = { properties = { speed = 5, jump = 6, turn = 540 } }

function Hero:on_start()
    self.body = self.entity:find("body")
    self.camera = maze.find("camera"):script()
end

function Hero:on_update(dt)
    local p, input = self.properties, maze.input
    local x, z = maze.math.ground_move(input.axis("move_x"), -input.axis("move_z"), self.camera.yaw)
    local _, y = self.entity:velocity()
    if self.entity:on_ground() and input.pressed("jump") then y = p.jump end
    self.entity:set_velocity(x * p.speed, y, z * p.speed)
    self.body:face(x, 0, z, p.turn * dt)

    -- Whoever falls off the island starts again.
    local _, height = self.entity:position()
    if height < -10 then self.entity:teleport(0, 0, 8) end
end

return Hero
```

`ground_move` turns "right" and "forward" of the player into x and z of the world. `face` turns the body by at most 540 degrees per second, which looks smoother than a jump.

Add the script to `assets.json`:

<!-- append: firefly-island/assets.json -->
```json
{ "id": "scripts/camera", "type": "script", "path": "scripts/camera.lua" }
```

And give it to the camera in `scenes/island.json`. Replace the line `"Camera3D": {} } },`:

<!-- replace: firefly-island/scenes/island.json | "Camera3D": {} } }, -->
```json
"Camera3D": {},
"Script": { "script": "scripts/camera" } } },
```

Run it, click into the window, and look around with the mouse. With a gamepad, use the right stick.

![The camera is close to the hero, who has turned to the left and shows a yellow nose](images/tutorial-3d-3.png)

## Step 4: things to climb and to push

A level needs more blocks. So that you do not write the same four lines again and again, describe one in a *prefab*, a template. `firefly-island/prefabs/block.json`:

```json
{
  "version": 2,
  "name": "block",
  "components": {
    "Transform": {},
    "MeshRenderer": { "shape": "box", "color": [200, 160, 120] },
    "Collider3D": {}
  }
}
```

`firefly-island/prefabs/crate.json` is a block that moves. That is what `RigidBody3D` does: gravity pulls it, and others can push it.

```json
{
  "version": 2,
  "name": "crate",
  "components": {
    "Transform": {},
    "MeshRenderer": { "shape": "box", "color": [150, 95, 55] },
    "RigidBody3D": { "mass": 20 },
    "Collider3D": {}
  }
}
```

`mass` is in kilograms. Without it, the engine takes the weight of water, and a cubic metre of water weighs 1000 kilograms: nobody pushes that.

Add both to `assets.json`:

<!-- append: firefly-island/assets.json -->
```json
{ "id": "prefabs/block", "type": "prefab", "path": "prefabs/block.json" },
{ "id": "prefabs/crate", "type": "prefab", "path": "prefabs/crate.json" }
```

And build the level at the end of the list in `scenes/island.json`. Each entry says only what is different from the prefab:

<!-- append: firefly-island/scenes/island.json -->
```json
{ "prefab": "prefabs/block", "components": { "Transform": { "position": [-11, 1.1, -5], "scale": [4, 2.2, 4] } } },
{ "prefab": "prefabs/block", "components": { "Transform": { "position": [-13, 1.7, -11], "scale": [5, 3.4, 5] } } },
{ "prefab": "prefabs/block", "components": { "Transform": { "position": [9, 1.3, -6], "scale": [5, 2.6, 5] } } },
{ "prefab": "prefabs/crate", "components": { "Transform": { "position": [8, 0.5, 2] } } },
{ "prefab": "prefabs/crate", "components": { "Transform": { "position": [10, 0.5, 4], "rotation": [0, 30, 0] } } }
```

Run it. The blocks on the left are a stair: 1 metre, 2.2 metres, 3.4 metres. The hero jumps about 1.8 metres high, so the block on the right is too high with its 2.6 metres. What could help? Push a crate to it and climb on that.

![The hero between two crates, in front of the high block](images/tutorial-3d-4.png)

## Step 5: fireflies and a score

`firefly-island/prefabs/firefly.json` is a small yellow ball. Its collider is larger than the ball, so that it is easy to catch, and it is a *sensor*: it notices who touches it, but blocks nobody.

```json
{
  "version": 2,
  "name": "firefly",
  "tags": ["firefly"],
  "components": {
    "Transform": {},
    "MeshRenderer": { "shape": "sphere", "color": [255, 220, 90] },
    "Collider3D": { "shape": "sphere", "size": [4, 4, 4], "sensor": true },
    "Script": { "script": "scripts/firefly" }
  }
}
```

A sphere has a diameter of 1 metre. That is a fat firefly, so make it smaller: replace the line `"Transform": {},` in the prefab. The collider shrinks with it, from 4 metres to 1.

<!-- replace: firefly-island/prefabs/firefly.json | "Transform": {}, -->
```json
"Transform": { "scale": [0.25, 0.25, 0.25] },
```

`firefly-island/scripts/firefly.lua` lets it float up and down, and vanish when the hero comes:

```lua
local Firefly = {}

function Firefly:on_start()
    self.x, self.y, self.z = self.entity:position()
end

function Firefly:on_update(dt)
    local wave = math.sin(maze.time.now() * 2 + self.x)
    self.entity:set_position(self.x, self.y + wave * 0.2, self.z)
end

function Firefly:on_contact_begin(other)
    if other:has_tag("player") then
        maze.events.emit("firefly_caught")
        self.entity:destroy()
    end
end

return Firefly
```

`+ self.x` makes each one float at another time.

The firefly does not count. It *emits* an event, and the script with the rules of the game listens. `firefly-island/scripts/game.lua`:

```lua
local Game = {}

function Game:on_start()
    self.caught = 0
    self.total = #maze.find_all("firefly")
    maze.events.on("firefly_caught", function() self:count() end)
    self:show_score()
end

function Game:count()
    self.caught = self.caught + 1
    self:show_score()
    if self.caught == self.total then
        maze.log.info("all fireflies caught")
        maze.find("message"):set("Text", { text = "All fireflies caught!\n\nPress Enter" })
    end
end

function Game:show_score()
    maze.find("score"):set("Text", { text = "Fireflies: " .. self.caught .. " / " .. self.total })
end

function Game:on_update(dt)
    if self.caught == self.total and maze.input.pressed("restart") then
        maze.scene.load("scenes/island")
    end
end

return Game
```

Add the new files to `assets.json`:

<!-- append: firefly-island/assets.json -->
```json
{ "id": "prefabs/firefly", "type": "prefab", "path": "prefabs/firefly.json" },
{ "id": "scripts/firefly", "type": "script", "path": "scripts/firefly.lua" },
{ "id": "scripts/game", "type": "script", "path": "scripts/game.lua" }
```

And six fireflies, two texts and the rules to `scenes/island.json`:

<!-- append: firefly-island/scenes/island.json -->
```json
{ "prefab": "prefabs/firefly", "components": { "Transform": { "position": [0, 1, 2] } } },
{ "prefab": "prefabs/firefly", "components": { "Transform": { "position": [-6, 2, -2] } } },
{ "prefab": "prefabs/firefly", "components": { "Transform": { "position": [-11, 3.2, -5] } } },
{ "prefab": "prefabs/firefly", "components": { "Transform": { "position": [-13, 4.4, -11] } } },
{ "prefab": "prefabs/firefly", "components": { "Transform": { "position": [9, 3.6, -6] } } },
{ "prefab": "prefabs/firefly", "components": { "Transform": { "position": [16, 1, 8] } } },
{ "name": "score", "components": {
    "Transform": { "position": [24, 20] },
    "Text": { "size": 36, "space": "screen" } } },
{ "name": "message", "components": {
    "Transform": { "position": [640, 260] },
    "Text": { "size": 56, "pivot": [0.5, 0.5], "align": "center", "space": "screen" } } },
{ "name": "game", "components": {
    "Script": { "script": "scripts/game" } } }
```

The engine has a small font of its own for texts in 3D projects. It knows the letters of European languages; for other letters or another look, add a font file as in the [2D tutorial](tutorial.md#step-3-stars). Text lies flat on the screen and has nothing to do with metres. The screen is 1280 units wide and 720 high here, whatever the size of the window, 0, 0 is the top left corner, and y points **down** there, as in a 2D game.

Run it. You have a game with a goal!

![The hero on the first step, fireflies above the others, and the score in the corner](images/tutorial-3d-5.png)

## Step 6: a model that moves its legs

Until now you needed no file for the forms. Now somebody else takes the place of the capsule: *Fenn*, the little stove from the sample game *Warm by Nightfall*. He is in the public domain too. Copy `samples/warm-by-nightfall/models/fenn.glb` to `firefly-island/models/fenn.glb`.

A `.glb` file is a *glTF* model. Blender and most other 3D programs can write it. One file holds the form, the colours and the animations.

<!-- append: firefly-island/assets.json -->
```json
{ "id": "models/fenn", "type": "model", "path": "models/fenn.glb" }
```

In `scenes/island.json`, replace the two entities `body` and `nose` with this one:

<!-- replace: firefly-island/scenes/island.json | "name": "body" | "color": [255, 220, 90] -->
```json
{ "name": "body", "id": "body", "parent": "hero", "components": {
    "Transform": {},
    "MeshRenderer": { "model": "models/fenn" },
    "Animator": { "animation": "idle", "blend_with": ["walk", "run"] } } },
```

Fenn's feet are at 0, 0, 0 in the file, as in most models of people and animals, so the body needs no position any more. He is smaller than the capsule. Change the line `"CharacterController3D": {},` of the hero, so that he fits:

<!-- replace: firefly-island/scenes/island.json | "CharacterController3D": {}, -->
```json
"CharacterController3D": { "radius": 0.36, "height": 1.2 },
```

The `Animator` plays the animations by their names. `blend_with` says: between standing, walking and running there is no sudden change, the engine mixes them. The number `blend` goes from 0 (`idle`) through 1 (`walk`) to 2 (`run`). The script sets it from the speed. Replace `firefly-island/scripts/hero.lua` for the last time:

```lua
local Hero = { properties = { speed = 5, jump = 6, turn = 540 } }

function Hero:on_start()
    self.body = self.entity:find("body")
    self.camera = maze.find("camera"):script()
    self.pace = 0
end

function Hero:on_update(dt)
    local p, input = self.properties, maze.input
    local x, z = maze.math.ground_move(input.axis("move_x"), -input.axis("move_z"), self.camera.yaw)
    local _, y = self.entity:velocity()
    if not self.entity:on_ground() then
        self.body:play("jump", { loop = false })
    elseif input.pressed("jump") then
        y = p.jump
    else
        self.body:play("idle", { blend_with = { "walk", "run" } })
    end
    self.entity:set_velocity(x * p.speed, y, z * p.speed)
    self.body:face(x, 0, z, p.turn * dt)

    -- 0 stands, 1 walks, 2 runs. damp goes there softly.
    self.pace = maze.math.damp(self.pace, maze.math.length(x, z) * 2, 10, dt)
    self.body:set_blend(self.pace)

    local _, height = self.entity:position()
    if height < -10 then self.entity:teleport(0, 0, 8) end
end

return Hero
```

`play` does nothing when the animation already plays, so the script may call it in every step.

Run it. With a gamepad, push the stick only a little: Fenn walks. Push it all the way: he runs.

![Fenn, a small round stove with arms and legs, walks over the island](images/tutorial-3d-6.png)

A model of your own may look the wrong way, because many files have their front at +z. Turn it in the manifest: `"options": { "rotation": [0, 180, 0] }`. `"scale"` in the same place helps when it was not made in metres.

## Step 7: evening

Fireflies are out at night. Replace the line with `"Environment":` in `scenes/island.json`:

<!-- replace: firefly-island/scenes/island.json | "Environment": -->
```json
"Environment": { "sky_color": [16, 24, 64], "horizon_color": [88, 84, 150], "ground_color": [24, 32, 64],
    "exposure": 0.8 } } },
```

The sun becomes the moon: replace its line `"DirectionalLight": {} } },`.

<!-- replace: firefly-island/scenes/island.json | "DirectionalLight": {} } }, -->
```json
"DirectionalLight": { "color": [150, 180, 255], "intensity": 0.8 } } },
```

A *material* says how a surface looks: its colour, how rough or metallic it is, and whether it glows. `firefly-island/materials/glow.json` glows six times as bright as its colour, and the engine draws a soft shine around it:

```json
{
  "version": 1,
  "base_color": [255, 220, 90, 255],
  "emissive": [255, 200, 70],
  "emissive_strength": 6
}
```

`firefly-island/materials/stone.json` is for the blocks. A small `roughness` shines like water, 1 is dull like chalk:

```json
{
  "version": 1,
  "base_color": [150, 150, 165, 255],
  "roughness": 0.5
}
```

The shine is only in the picture. To light the ground, a firefly needs a real light. Replace the `MeshRenderer` line in `firefly-island/prefabs/firefly.json`:

<!-- replace: firefly-island/prefabs/firefly.json | "MeshRenderer" -->
```json
"MeshRenderer": { "shape": "sphere", "materials": ["materials/glow"], "cast_shadows": false },
"PointLight": { "color": [255, 200, 90], "intensity": 3, "range": 7 },
```

And the `MeshRenderer` line in `firefly-island/prefabs/block.json`. All blocks change at once; that is what a prefab is for:

<!-- replace: firefly-island/prefabs/block.json | "MeshRenderer" -->
```json
"MeshRenderer": { "shape": "box", "materials": ["materials/stone"] },
```

One lamp for the start of the island. Copy `samples/warm-by-nightfall/models/lamp_post.glb` to `firefly-island/models/lamp_post.glb`, and add to `assets.json`:

<!-- append: firefly-island/assets.json -->
```json
{ "id": "materials/glow", "type": "material", "path": "materials/glow.json" },
{ "id": "materials/stone", "type": "material", "path": "materials/stone.json" },
{ "id": "models/lamp_post", "type": "model", "path": "models/lamp_post.glb" }
```

The model has three materials of its own. `"materials"` replaces them in their order, and `""` keeps one: here only the third, the glass of the lantern, becomes our `glow`. A model gives no light, so the light is a child of it, at the place of the lantern. This light casts shadows, which costs time, so give `cast_shadows` only to a few important lights. Add to `scenes/island.json`:

<!-- append: firefly-island/scenes/island.json -->
```json
{ "name": "lamp", "id": "lamp", "components": {
    "Transform": { "position": [3, 0, 5] },
    "MeshRenderer": { "model": "models/lamp_post", "materials": ["", "", "materials/glow"] },
    "Collider3D": { "shape": "cylinder", "size": [0.24, 2.5, 0.24], "offset": [0, 1.25, 0] } } },
{ "name": "lamp-light", "parent": "lamp", "components": {
    "Transform": { "position": [-0.48, 1.9, 0] },
    "PointLight": { "color": [255, 180, 100], "intensity": 12, "range": 12, "cast_shadows": true } } }
```

Run it.

![Fenn in the evening next to the lamp, with glowing fireflies in the distance](images/tutorial-3d-7.png)

## Step 8: sparks, and settings for slow computers

*Particles* are many small pictures that fly. They make fire, smoke, rain and sparks. This prefab throws 40 sparks once, when it appears. `firefly-island/prefabs/sparks.json`:

```json
{
  "version": 2,
  "name": "sparks",
  "components": {
    "Transform": {},
    "ParticleEmitter3D": {
      "rate": 0, "burst": 40, "spread": 180, "speed": 3, "speed_random": 0.7,
      "lifetime": 1.2, "lifetime_random": 0.5, "gravity": 2,
      "size_start": 0.1, "size_end": 0.02,
      "color_start": [255, 220, 120], "color_end": [255, 120, 30, 0],
      "intensity": 4, "blend": "additive"
    }
  }
}
```

<!-- append: firefly-island/assets.json -->
```json
{ "id": "prefabs/sparks", "type": "prefab", "path": "prefabs/sparks.json" }
```

A caught firefly leaves sparks behind. In `scripts/firefly.lua`, add this above the line `self.entity:destroy()`:

<!-- insert: firefly-island/scripts/firefly.lua | self.entity:destroy() -->
```lua
local x, y, z = self.entity:position()
local sparks = maze.spawn("prefabs/sparks", { x = x, y = y, z = z })
maze.timer.after(2, function() sparks:destroy() end)
```

Not every computer has a fast graphics card. The engine has three qualities, `low`, `medium` and `high`. Let the player choose with a key. Add the action to `project.json`, above `jump`:

<!-- insert: firefly-island/project.json | "jump": -->
```json
"quality": ["key:q", "pad:back"],
```

and the quality at the start, above `"input"`:

<!-- insert: firefly-island/project.json | "input": { -->
```json
"graphics": { "quality": "medium" },
```

In `scripts/game.lua`, add this above the line `if self.caught == self.total and`:

<!-- insert: firefly-island/scripts/game.lua | if self.caught == self.total and -->
```lua
if maze.input.pressed("quality") then
    local after = { low = "medium", medium = "high", high = "low" }
    maze.graphics.set({ quality = after[maze.graphics.get().quality] })
    self:show_score()
end
```

And let the score show it. Replace the line in `show_score`:

<!-- replace: firefly-island/scripts/game.lua | maze.find("score"):set( -->
```lua
maze.find("score"):set("Text", { text = "Fireflies: " .. self.caught .. " / " .. self.total
    .. "\nQuality: " .. maze.graphics.get().quality .. " (Q)" })
```

Run it, catch a firefly, and press Q a few times. Look at the edges of the shadows. Single parts can be changed too, such as `maze.graphics.set({ shadow_distance = 40 })`; [all keys](architecture.md#graphics-settings) are in the reference.

![Sparks fly where a firefly was caught, next to the lamp](images/tutorial-3d-8.png)

## Step 9: change it

The island is yours now. Some ideas, from easy to hard:

1. Move the blocks and fireflies, and build a longer way.
2. Play a sound at each firefly, from its place: `maze.audio.play("sounds/coin", { x = x, y = y, z = z })`. The [2D tutorial](tutorial.md#step-5-sound-and-a-picture) shows how to add the file.
3. Write your material `materials/grass.json` for the island.
4. Show the time, and keep the best one with `maze.save.write` and `maze.save.read`.
5. A platform that moves: `RigidBody3D` with `"type": "kinematic"`, and a script that changes its velocity with `maze.timer.every`. Characters on it go with it.
6. Make a model in Blender, export it as glTF (`.glb`), and use it for the crates.

You do not have to write scenes by hand. Open the same folder in the editor with `maze_editor firefly-island`, move things with the mouse, press Play, and save.

Read on:

- [Engine guide](guide.md): how the parts fit together.
- [Lua API](lua-api.md#3d-scenes): everything a script can do in 3D.
- [Components for 3D scenes](components.md#components-for-3d-scenes): all fields, units and defaults.
- [Samples](../samples/README.md): *Warm by Nightfall* is a complete 3D game to read and change.

## When something goes wrong

Read the messages in the terminal. They name the file, the entity and the line.

| Problem | Look at |
|---|---|
| The program ends at once | the first line with `error`. Often a missing comma in a JSON file, or a misspelled component name |
| `no graphics device for 3D found` | update the driver of the graphics card. On Windows, try Vulkan instead of Direct3D 12: set the environment variable `MAZE_GPU_BACKEND` to `vulkan` |
| Everything is black | is there a `Camera3D`, and an `Environment` or a light? Does the camera look at something, with a smaller z than its own? |
| The hero falls through the ground | the ground needs a `Collider3D` |
| The hero does not turn, or the camera does not move | the error in the terminal. A script stops after an error, until you save it again |
| `entity "body" has no Animator` | `play` and `set_blend` need a model with animations. Leave them out for simple forms |
| A crate does not move | its `mass`. Without one, a crate of 1 metre weighs 1000 kilograms |
| Text does not appear | its position must be between 0, 0 and 1280, 720. If only some letters are missing, it needs a `font` that has them |
| A model is too large, too small, or looks the wrong way | `scale` and `rotation` in the manifest, see step 6 |
| You want to see the colliders | call `maze.debug.show_colliders(true)` in a script |
