# Tutorial: your first game

In this tutorial you make a small game called *Star Catcher*. You move a square, collect stars, and stay away from red balls. It takes about an hour. You need no experience with game engines, and only a little with programming.

You write two kinds of files: data (JSON) and scripts (Lua). There is nothing to compile.

After each step you can run the game. If something does not work, see [When something goes wrong](#when-something-goes-wrong).

## Before you start

You need the program `maze_player`, a text editor, and the folder `samples`, from which you copy a font, two sounds and a picture.

- **With a package** (from the releases page): unpack it. The programs and `samples` are at the top of the unpacked folder. Make your game there too, and start it with `./maze_player star-catcher`, on Windows with `.\maze_player.exe star-catcher`.
- **Built from source**, as described in the [README](../README.md): work in the folder of the repository. The program is `./build/release/bin/maze_player`, or `./build/debug/bin/maze_player` for a debug build.

In the commands below, `maze_player` stands for the program on your computer.

This tutorial makes a flat, 2D game. When you have done it, go on with the [3D tutorial](tutorial-3d.md).

## Step 1: a window with a square

Make a folder named `star-catcher`. A game is a folder with files in it. Make these three files.

`star-catcher/project.json` describes the game: its name, the size of the picture, and the first scene.

```json
{
  "version": 1,
  "name": "Star Catcher",
  "id": "star-catcher",
  "window": { "width": 640, "height": 360, "scale": 2 },
  "clear_color": [30, 30, 50],
  "start_scene": "scenes/game"
}
```

The picture is always 640 units wide and 360 high. `scale` makes the window twice as large.

`star-catcher/assets.json` is the *manifest*. It lists every file the game uses and gives each one a name, its ID. Everywhere else you write the ID, never the path.

```json
{
  "version": 1,
  "assets": [
    { "id": "scenes/game", "type": "scene", "path": "scenes/game.json" }
  ]
}
```

`star-catcher/scenes/game.json` is a *scene*. A scene is a list of *entities*, the things in the game. An entity is made of *components*, and each component gives it one ability. This one has a place (`Transform`) and a look (`Shape`).

```json
{
  "version": 1,
  "entities": [
    {
      "name": "player",
      "components": {
        "Transform": { "position": [320, 180] },
        "Shape": { "size": [24, 24], "color": [90, 200, 255] }
      }
    }
  ]
}
```

Now run it:

```
maze_player star-catcher
```

You see a blue square in the middle. Position `[0, 0]` is the top left corner; x grows to the right and y grows **down**.

## Step 2: move the player

Add the input to the project. An *axis* is a number from -1 to 1. We name ours `move_x` and `move_y`, and say which keys change them. Replace `star-catcher/project.json`:

```json
{
  "version": 1,
  "name": "Star Catcher",
  "id": "star-catcher",
  "window": { "width": 640, "height": 360, "scale": 2 },
  "clear_color": [30, 30, 50],
  "start_scene": "scenes/game",
  "input": {
    "actions": {
      "restart": ["key:return", "pad:start"],
      "quit": ["key:escape"]
    },
    "axes": {
      "move_x": { "negative": ["key:left", "key:a"], "positive": ["key:right", "key:d"], "analog": ["pad:left_x"] },
      "move_y": { "negative": ["key:up", "key:w"], "positive": ["key:down", "key:s"], "analog": ["pad:left_y"] }
    }
  }
}
```

Write your first script, `star-catcher/scripts/player.lua`:

```lua
local Player = {
    properties = { speed = 200 },
}

function Player:on_update(dt)
    local x = maze.input.axis("move_x")
    local y = maze.input.axis("move_y")
    self.entity:set_velocity(x * self.properties.speed, y * self.properties.speed)
end

return Player
```

A script returns a table with functions. The engine calls `on_update` 60 times per second. `self.entity` is the entity the script belongs to.

`properties` are settings with their default values. A scene can change them without touching the script.

Tell the manifest about the script. `star-catcher/assets.json`:

```json
{
  "version": 1,
  "assets": [
    { "id": "scenes/game", "type": "scene", "path": "scenes/game.json" },
    { "id": "scripts/player", "type": "script", "path": "scripts/player.lua" }
  ]
}
```

Finally give the player three more components, and put walls around the screen. `RigidBody` makes an entity move by physics, `Collider` gives it a solid shape, and `Script` runs the script. An entity with only a `Collider` never moves: a wall. `star-catcher/scenes/game.json`:

```json
{
  "version": 1,
  "entities": [
    {
      "name": "player",
      "tags": ["player"],
      "components": {
        "Transform": { "position": [320, 180] },
        "Shape": { "size": [24, 24], "color": [90, 200, 255], "layer": 2 },
        "RigidBody": { "fixed_rotation": true },
        "Collider": { "size": [24, 24], "friction": 0 },
        "Script": { "script": "scripts/player" }
      }
    },
    {
      "name": "wall-top",
      "components": {
        "Transform": { "position": [320, 4] },
        "Shape": { "size": [640, 8], "color": [100, 100, 140] },
        "Collider": { "size": [640, 8], "friction": 0 }
      }
    },
    {
      "name": "wall-bottom",
      "components": {
        "Transform": { "position": [320, 356] },
        "Shape": { "size": [640, 8], "color": [100, 100, 140] },
        "Collider": { "size": [640, 8], "friction": 0 }
      }
    },
    {
      "name": "wall-left",
      "components": {
        "Transform": { "position": [4, 180] },
        "Shape": { "size": [8, 360], "color": [100, 100, 140] },
        "Collider": { "size": [8, 360], "friction": 0 }
      }
    },
    {
      "name": "wall-right",
      "components": {
        "Transform": { "position": [636, 180] },
        "Shape": { "size": [8, 360], "color": [100, 100, 140] },
        "Collider": { "size": [8, 360], "friction": 0 }
      }
    }
  ]
}
```

Run the game and move with the arrow keys. The walls stop you.

**Try this:** leave the game running, change `speed = 200` to `speed = 400` in the script's `on_update` (write `x * 400`), and save. The running game uses the new code at once. This is *hot reload*. Change it back afterwards.

## Step 3: stars

We need many stars, so we describe one star in a *prefab*: a template that scripts can copy. `star-catcher/prefabs/star.json`:

```json
{
  "version": 1,
  "name": "star",
  "tags": ["star"],
  "components": {
    "Transform": { "rotation": 45 },
    "Shape": { "size": [14, 14], "color": [255, 220, 90], "layer": 1 },
    "Collider": { "size": [14, 14], "sensor": true },
    "Script": { "script": "scripts/star" }
  }
}
```

A *sensor* notices what touches it but does not block it.

`star-catcher/scripts/star.lua` makes the star turn, and vanish when the player touches it:

```lua
local Star = {}

function Star:on_update(dt)
    self.entity:set_rotation(self.entity:rotation() + 90 * dt)
end

function Star:on_contact_begin(other)
    if other:has_tag("player") then
        maze.events.emit("star_collected")
        self.entity:destroy()
    end
end

return Star
```

`dt` is the time since the last step, in seconds. "90 times dt per step" is 90 degrees per second.

The star does not count points itself. It *emits* an event, and whoever is interested can listen. That is the job of a script for the rules of the game, `star-catcher/scripts/game.lua`:

```lua
local Game = {
    properties = { stars_to_win = 10 },
}

function Game:on_start()
    self.score = 0
    maze.events.on("star_collected", function()
        self.score = self.score + 1
        self:show_score()
        self:spawn_star()
    end)
    self:show_score()
    self:spawn_star()
end

function Game:show_score()
    maze.find("score"):set("Text", { text = "Stars: " .. self.score .. " / " .. self.properties.stars_to_win })
end

function Game:spawn_star()
    maze.spawn("prefabs/star", { x = math.random(40, 600), y = math.random(50, 320) })
end

function Game:on_update()
    if maze.input.pressed("quit") then maze.quit() end
end

return Game
```

`on_start` runs once, when the scene begins. `maze.find` finds an entity by its name; the one named `score` comes next.

Text needs a font. Copy `samples/shooter/fonts/press-start.ttf` to `star-catcher/fonts/press-start.ttf`. (If you publish your game, also copy the licence file next to it.)

Put the new files into the manifest, `star-catcher/assets.json`:

```json
{
  "version": 1,
  "assets": [
    { "id": "scenes/game", "type": "scene", "path": "scenes/game.json" },
    { "id": "prefabs/star", "type": "prefab", "path": "prefabs/star.json" },
    { "id": "scripts/player", "type": "script", "path": "scripts/player.lua" },
    { "id": "scripts/star", "type": "script", "path": "scripts/star.lua" },
    { "id": "scripts/game", "type": "script", "path": "scripts/game.lua" },
    { "id": "fonts/press-start", "type": "font", "path": "fonts/press-start.ttf" }
  ]
}
```

Add these two entities to the list in `scenes/game.json`, after `wall-right`. Do not forget the comma between entities.

<!-- append: star-catcher/scenes/game.json -->
```json
{
  "name": "score",
  "components": {
    "Transform": { "position": [16, 16] },
    "Text": { "font": "fonts/press-start", "size": 16, "layer": 10, "space": "screen" }
  }
},
{
  "name": "game",
  "components": { "Script": { "script": "scripts/game" } }
}
```

`"space": "screen"` keeps the text at the same place on the screen, even if the game had a moving camera.

Run it and collect stars.

## Step 4: danger

A game needs a risk. `star-catcher/prefabs/ball.json` is a red ball that bounces forever: `restitution` 1 means that it loses no speed when it hits something.

```json
{
  "version": 1,
  "name": "ball",
  "tags": ["ball"],
  "components": {
    "Transform": {},
    "Shape": { "shape": "circle", "size": [18, 18], "color": [255, 80, 80], "layer": 1 },
    "RigidBody": {},
    "Collider": { "shape": "circle", "size": [18, 18], "friction": 0, "restitution": 1 }
  }
}
```

The player listens for the touch. Replace `star-catcher/scripts/player.lua`:

```lua
local Player = {
    properties = { speed = 200 },
}

function Player:on_update(dt)
    local x = maze.input.axis("move_x")
    local y = maze.input.axis("move_y")
    self.entity:set_velocity(x * self.properties.speed, y * self.properties.speed)
end

function Player:on_contact_begin(other)
    if other:has_tag("ball") then
        maze.events.emit("player_hit")
        self.entity:destroy()
    end
end

return Player
```

The game now adds a ball for every second star, and knows how to end. Replace `star-catcher/scripts/game.lua`:

```lua
local Game = {
    properties = { stars_to_win = 10, ball_speed = 130 },
}

function Game:on_start()
    self.score = 0
    maze.events.on("star_collected", function() self:star_collected() end)
    maze.events.on("player_hit", function() self:finish("GAME OVER") end)
    self:show_score()
    self:spawn_star()
    self:spawn_ball()
end

function Game:star_collected()
    if self.finished then return end
    self.score = self.score + 1
    self:show_score()
    if self.score >= self.properties.stars_to_win then
        maze.find("player"):destroy()
        self:finish("YOU WIN!")
        return
    end
    self:spawn_star()
    if self.score % 2 == 0 then self:spawn_ball() end
end

function Game:show_score()
    maze.find("score"):set("Text", { text = "Stars: " .. self.score .. " / " .. self.properties.stars_to_win })
end

function Game:spawn_star()
    maze.spawn("prefabs/star", { x = math.random(40, 600), y = math.random(50, 320) })
end

-- Balls start in the corner that is farthest from the player.
function Game:spawn_ball()
    local px, py = maze.find("player"):position()
    local speed = self.properties.ball_speed
    maze.spawn("prefabs/ball", {
        x = px < 320 and 600 or 40,
        y = py < 180 and 320 or 50,
        velocity_x = px < 320 and -speed or speed,
        velocity_y = (py < 180 and -speed or speed) * (0.5 + math.random()),
    })
end

function Game:finish(message)
    self.finished = true
    maze.find("message"):set("Text", { text = message .. "\n\nPress Enter" })
end

function Game:on_update()
    if maze.input.pressed("quit") then maze.quit() end
    if self.finished and maze.input.pressed("restart") then
        maze.scene.load("scenes/game")
    end
end

return Game
```

Loading the scene again starts everything from the beginning. That is all a restart needs.

Add the ball to the manifest, `star-catcher/assets.json`:

```json
{
  "version": 1,
  "assets": [
    { "id": "scenes/game", "type": "scene", "path": "scenes/game.json" },
    { "id": "prefabs/star", "type": "prefab", "path": "prefabs/star.json" },
    { "id": "prefabs/ball", "type": "prefab", "path": "prefabs/ball.json" },
    { "id": "scripts/player", "type": "script", "path": "scripts/player.lua" },
    { "id": "scripts/star", "type": "script", "path": "scripts/star.lua" },
    { "id": "scripts/game", "type": "script", "path": "scripts/game.lua" },
    { "id": "fonts/press-start", "type": "font", "path": "fonts/press-start.ttf" }
  ]
}
```

And add the text for the message to `scenes/game.json`, after `game`:

<!-- append: star-catcher/scenes/game.json -->
```json
{
  "name": "message",
  "components": {
    "Transform": { "position": [320, 180] },
    "Text": { "font": "fonts/press-start", "size": 24, "pivot": [0.5, 0.5], "layer": 10, "space": "screen" }
  }
}
```

The *pivot* `[0.5, 0.5]` means that the position is the centre of the text and not its top left corner.

Run it. You have a game that can be won and lost!

## Step 5: sound and a picture

Copy these files into your game:

| From | To |
|---|---|
| `samples/platformer/sounds/coin.wav` | `star-catcher/sounds/coin.wav` |
| `samples/platformer/sounds/die.wav` | `star-catcher/sounds/die.wav` |
| `samples/shooter/images/player.png` | `star-catcher/images/player.png` |

The manifest is complete now. `star-catcher/assets.json`:

```json
{
  "version": 1,
  "assets": [
    { "id": "scenes/game", "type": "scene", "path": "scenes/game.json" },
    { "id": "prefabs/star", "type": "prefab", "path": "prefabs/star.json" },
    { "id": "prefabs/ball", "type": "prefab", "path": "prefabs/ball.json" },
    { "id": "scripts/player", "type": "script", "path": "scripts/player.lua" },
    { "id": "scripts/star", "type": "script", "path": "scripts/star.lua" },
    { "id": "scripts/game", "type": "script", "path": "scripts/game.lua" },
    { "id": "fonts/press-start", "type": "font", "path": "fonts/press-start.ttf" },
    { "id": "sounds/coin", "type": "sound", "path": "sounds/coin.wav" },
    { "id": "sounds/die", "type": "sound", "path": "sounds/die.wav" },
    { "id": "textures/player", "type": "texture", "path": "images/player.png" }
  ]
}
```

Play a sound where something happens. In `scripts/star.lua`, add a line above `maze.events.emit("star_collected")`:

<!-- insert: star-catcher/scripts/star.lua | maze.events.emit("star_collected") -->
```lua
maze.audio.play("sounds/coin")
```

In `scripts/player.lua`, add a line above `maze.events.emit("player_hit")`:

<!-- insert: star-catcher/scripts/player.lua | maze.events.emit("player_hit") -->
```lua
maze.audio.play("sounds/die")
```

To show the picture, replace the player's `Shape` line in `scenes/game.json` with a `Sprite`:

<!-- replace: star-catcher/scenes/game.json | "Shape": { "size": [24, 24], "color": [90, 200, 255], "layer": 2 }, -->
```json
"Sprite": { "texture": "textures/player", "layer": 2 },
```

The picture looks to the right. Let it turn to where it goes. In `scripts/player.lua`, add this above the line with `set_velocity`:

<!-- insert: star-catcher/scripts/player.lua | self.entity:set_velocity( -->
```lua
if x ~= 0 or y ~= 0 then
    self.entity:set_rotation(maze.math.angle(x, y))
end
```

## Step 6: change it

The game is yours now. Some ideas, from easy to hard:

1. Change `ball_speed` and `stars_to_win` for this scene only, with `properties` in the scene file: `"Script": { "script": "scripts/game", "properties": { "ball_speed": 200 } }`.
2. Show how long the player needed. `maze.time.now()` is the time since the scene started.
3. Keep the best time with `maze.save.write` and `maze.save.read`.
4. Add a title scene. Make a new scene file, add it to the manifest, and change `start_scene`.
5. Add a pause with `maze.scene.set_paused`.

You do not have to write scene files by hand. Open the same folder in the editor, `maze_editor star-catcher`, move things with the mouse, and save.

Read on:

- [Engine guide](guide.md): how the parts fit together.
- [Lua API](lua-api.md): everything a script can do.
- [Components](components.md): everything an entity can have.
- [3D tutorial](tutorial-3d.md): a second small game, with a camera, light and models.
- [Samples](../samples/README.md): nine finished games to read and change.

## When something goes wrong

Read the messages in the terminal. They name the file, the entity and the line.

| Problem | Look at |
|---|---|
| The program ends at once | the first line with `error`. Often a missing comma in a JSON file, or a misspelled component name |
| An entity is missing | whether its asset is in `assets.json` with the right type and path |
| A script stopped | the error in the terminal. Fix the script and save; it continues without a restart |
| Things pass through each other | both need a `Collider`, and at least one of them a `RigidBody`. A sensor never blocks |
| You want to see the colliders | call `maze.debug.show_colliders(true)` in a script |
