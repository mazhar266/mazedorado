Mazedorado is a general purpose 2D and 3D game engine in C++20 with Lua, for Linux, Windows and macOS. A game is a folder with data files and Lua scripts. The engine knows nothing about the rules of a game, so nobody has to change C++ to make one.

![1971, a 3D sample game: Rafiq meets the teacher Amina in front of the village school](images/1971.jpg)

*[1971: The Last Ferry](1971-The-Last-Ferry)* is one of the nine [sample games](Sample-Games): in a Bengali village in August 1971, Rafiq helps the teacher Amina reunite three families and bring them to the last boat.

## Where to start

| You want to | Read |
|---|---|
| play the sample games | [Quick start](Quick-Start), then [Sample games](Sample-Games) |
| make your first game | [2D tutorial](Tutorial-2D) or [3D tutorial](Tutorial-3D) |
| understand how a game is put together | [Engine guide](Engine-Guide) |
| build levels with the mouse | [Editor](Editor) |
| know how to do one certain thing | [How do I…?](How-Do-I) |
| look up a function or a field | [Lua API](Lua-API), [Lua API for 3D](Lua-API-3D), [Components](Components), [Components for 3D](Components-3D) |
| give your finished game to others | [Publishing](Engine-Guide#publishing) |
| solve a problem | [Troubleshooting](Troubleshooting) |
| work on the engine itself | [Contributing](Contributing), [Architecture](Architecture) |

## What a game looks like

```
my-game/
  project.json      name, window, input, first scene
  assets.json       every file and its ID
  scenes/           what exists when a level starts
  prefabs/          templates for things that exist many times
  scripts/          the rules of the game, in Lua
```

A script gives a thing its behaviour. This one moves a player with the keyboard or a gamepad:

```lua
local Player = { properties = { speed = 120 } }

function Player:on_update(dt)
    local x = maze.input.axis("move_x")
    local y = maze.input.axis("move_y")
    self.entity:set_velocity(x * self.properties.speed, y * self.properties.speed)
end

return Player
```

Run the game with `maze_player my-game`, or open it with `maze_editor my-game`. When you save a script while the game runs, the new code is used at once.

## What the engine can do

| For all games | 2D | 3D |
|---|---|---|
| Lua scripts and assets that reload while the game runs | Sprites, animations, cameras, Tiled maps | glTF models, materials, skeletal animation |
| Scenes and prefabs in JSON, with parents and children | Rigid bodies with Box2D | Rigid bodies and a character controller with Jolt |
| Keyboard, mouse and gamepad through named actions | Text in all scripts, such as Bangla, Arabic and Hindi | Sun, lamps, shadows, sky, fog, water, weather |
| Sounds and music, also with a place in the world | | Effects such as reflections, depth of field and motion blur, with settings for slow and fast computers |
| Recorded input that plays a game by itself, for tests | | Many thousands of equal things, chosen by the processor or the graphics card |

## State of the project

Version 3 is on the branch `main`. Automatic tests build it and play its sample games on Linux, Windows and macOS. The computers of those tests have no graphics card. On a real one, an NVIDIA RTX 3060 Laptop, 1971 runs at 140 to 171 pictures per second in 1920 × 1080. The [roadmap](Roadmap) says for each part what is proven and what is not. [Versions and branches](Versions-and-Branches) explains the older versions.
