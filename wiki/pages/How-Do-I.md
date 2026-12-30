Find the task, follow the link. The pages behind the links have the details and examples.

## The project

| How do I… | Answer |
|---|---|
| start a new game? | **New project** in the [editor](Editor), or the first step of the [2D](Tutorial-2D) or [3D tutorial](Tutorial-3D) |
| choose between 2D and 3D? | [`"dimension"` in `project.json`](Project-Files#projectjson); the differences are in the [guide](Engine-Guide#3d) |
| add a picture, model or sound? | Drop the file on the window of the editor, or add it to the [manifest](Project-Files#asset-manifest) |
| set the size of the window? | [`window` in `project.json`](Engine-Guide#window) |
| fill wide and tall screens without black bars? | [`"fit": "expand"` and anchors](Player-Options#window-shapes) |
| bind keys, mouse and gamepad? | [Input in `project.json`](Project-Files#projectjson) and [`maze.input`](Lua-API#mazeinput) |

## Things in the game

| How do I… | Answer |
|---|---|
| make a wall, a character, a coin? | [Entities and components](Engine-Guide#entities-and-components) |
| use one thing many times? | A [prefab](Project-Files#prefab-file), and [`maze.spawn`](Lua-API#maze) |
| find a thing by name or by kind? | [`maze.find` and `maze.find_all`](Lua-API#maze) |
| let two things talk to each other? | [`entity:call`](Lua-API#entities) for one receiver, [events](Lua-API#mazeevents) for everybody |
| hang a sword on a hand? | [NodeAttachment](Components-3D#nodeattachment) in 3D, [parents and children](Architecture#parents-and-children) for all else |
| do something later, or again and again? | [`maze.timer`](Lua-API#mazetimer) |
| change the level? | [`maze.scene`](Lua-API#mazescene) |
| keep score when the level changes? | [`maze.state`](Lua-API#maze) |
| save the game? | [`maze.save`](Lua-API#mazesave) |

## Movement and physics

| How do I… | Answer |
|---|---|
| let something fall, bounce or be pushed? | [Physics](Engine-Guide#physics), [RigidBody](Components#rigidbody), [RigidBody3D](Components-3D#rigidbody3d) |
| notice that a player walks into an area? | A collider with `sensor`, and [`on_contact_begin`](Lua-API#script-files) |
| decide who can hit whom? | [Collision layers](Engine-Guide#physics) |
| find out what is in front of something? | [`maze.physics`](Lua-API#mazephysics), and [in 3D](Lua-API-3D#physics-in-3d) |
| make somebody walk and jump in 3D? | [CharacterController3D](Components-3D#charactercontroller3d), step 2 of the [3D tutorial](Tutorial-3D) |
| make a camera that follows? | [`maze.camera`](Lua-API#mazecamera) in 2D, [a third person game](Lua-API-3D#a-third-person-game) in 3D |

## Pictures and light

| How do I… | Answer |
|---|---|
| show a score or a menu? | [Text](Components#text) with `"space": "screen"` |
| write in Bangla, Arabic or Hindi? | A font that has the letters; see [Text](Components#text) |
| play an animation? | [SpriteAnimation](Components#spriteanimation) in 2D, [Animator](Components-3D#animator) in 3D |
| let feet stand on uneven ground, or eyes look at something? | [Bodies on top of animations](Components-3D#bodies-on-top-of-animations) |
| light a 3D scene? | [DirectionalLight](Components-3D#directionallight), [PointLight](Components-3D#pointlight), [SpotLight](Components-3D#spotlight), [Environment](Components-3D#environment) |
| make rain, puddles and wind? | [Weather](Components-3D#weather) and [land, plants, weather and water](Engine-Guide#land-plants-weather-and-water) |
| make a river or a pond? | [Water](Components-3D#water) |
| make sparks, smoke or dust? | [ParticleEmitter3D](Components-3D#particleemitter3d) |
| let players choose the graphics quality? | [Graphics settings](Lua-API-3D#graphics-settings) |

## Sound

| How do I… | Answer |
|---|---|
| play an effect or music? | [`maze.audio`](Lua-API#mazeaudio) |
| let a sound come from a place? | [AudioSource](Components#audiosource) and [SpatialSound](Components#spatialsound) |

## Testing and giving it to others

| How do I… | Answer |
|---|---|
| see values and errors? | [Finding errors](Engine-Guide#finding-errors) |
| let the computer play my game as a test? | [Testing without playing](Engine-Guide#testing-without-playing) |
| find out why the game is slow? | [Benchmark](Player-Options#benchmark) and [quality and speed](Engine-Guide#quality-and-speed) |
| make a folder that others can start? | [Publishing](Engine-Guide#publishing) |
