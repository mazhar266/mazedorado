# Editor

`maze_editor` makes and changes the same project folders that `maze_player` runs. Everything it writes is described in [architecture.md](architecture.md), so you can also edit the files by hand.

```
maze_editor [project folder] [--scene <id>] [--size <w>x<h>] [--font <file>] [--settings <folder>]
```

Without a folder, it shows a start screen:

- **Open a project** lists your last projects. Those that are not there any more are grey and can be removed from the list. Below, choose any other project folder.
- **New project** makes a folder for a new game.
- **Samples** lists the finished games that come with the engine: the folder `samples` beside the program, or in the source code.

A new 2D project has one scene with a camera, and input for moving, `jump` and `fire`. A new 3D project is a small playground: a hero who walks and jumps, a camera that follows, boxes and dominoes to push, a ramp to climb. It has two short scripts and no other files, so it is easy to change. A 3D project can also have 2D scenes, for example for menus; a 2D project cannot have 3D scenes.

![The start screen](images/editor-start.png)

![The editor with a level of the platformer sample](images/editor.png)

## Make a small level

1. Start `maze_editor`, choose **New project**, type a name, pick a folder and press **Create**.
2. For a game with gravity, open **File > Project settings** and set **Gravity** to 0 and 900. **Save** opens the project again.
3. Press **+ Create > Solid block**. In the inspector, set the size in both `Shape` and `Collider`, for example 320 and 32. Drag the block to the bottom of the scene.
4. Press **Import...** in the asset browser and choose a picture, or drop the file onto the window. Drag it from the list into the scene.
5. With the new entity selected, press **+ Add component** and add a `Collider`, then a `RigidBody`. A new collider is 32 x 32: change its `size` until the green outline fits the picture.
6. Right click the entity and choose **Save as prefab...**. Now drag the prefab from the asset browser into the scene as often as you like.
7. Press **Play** (F5). Press it again to go back: the scene is as it was before.
8. Save with Ctrl+S.

To give an entity behaviour, press **New script...**, drag the script onto the entity (in the scene or in the list), and double click it in the list to open it in your text editor. Saved changes are used at once, also while the game runs. The [Lua API](lua-api.md) lists what scripts can do.

## Try a new 3D project

1. Start `maze_editor`, choose **New project**, type a name, choose **3D**, pick a folder and press **Create**.
2. Press **Play** (F5). Walk with W, A, S and D, jump with Space, look around with the mouse. Push the boxes, and the first domino. A gamepad works too.
3. Press Esc to get the mouse back. A click on the picture gives it to the game again.
4. Press **Play** again to stop. Everything is where it was.
5. Select `hero` in the list of entities. In the inspector, below `Script`, change **jump** to 12 and play again.
6. Double click `scripts/character` in the asset browser to see how it works. Changes to a script are used at once when you save it, also while the game runs.

![A new 3D project](images/editor-new-3d.png)

## Make a small 3D level

1. Make a 3D project as above. Choose **File > New 3D scene** for an empty scene with a camera, a sun, a ground and a sky.
2. Press **+ Create > Physics > Solid block**. It stands on the ground in the middle of the view. Press **R** and drag the red handle to make it wider.
3. Press **+ Create > Physics > Physics body** for a box that falls. Press **W** and drag the green arrow up.
4. Press **New material...** and type a name. Choose its colour and roughness at the right of the asset browser, then drag it from the list onto the block.
5. Press **Import...** and choose a model (`.glb` or `.gltf`), or drop the file onto the window. Drag it from the list into the scene. If it is far too large or looks backwards, change **scale** or **rotation** beside its preview.
6. Press **+ Create > Light and sky > Point light**. In the list of entities, drag the light onto the model: now it goes along with it.
7. Right click the model in the list and choose **Save as prefab...**. The light is part of the prefab. Drag the prefab from the asset browser into the scene as often as you like.
8. The small picture in the corner shows what the game's camera sees. Select `camera` and move it until you like the picture.
9. Press **Play** (F5), and again to go back. Save with Ctrl+S and type a name.
10. **+ Create > Physics > Character** adds somebody who walks and jumps. To start the game with this scene, choose it as **Start scene** in **File > Project settings**.

![A small 3D level in the editor](images/editor-3d.png)

## Panels

**Scene** shows the scene while you edit and the game while it runs. The blue frame is what a camera shows. Green outlines are colliders, yellow ones are sensors. A diamond marks an entity that draws nothing. Things in screen space, such as a score, are drawn from the top left corner of the panel; the pink frame marks the size of the game's screen.

**Entities** is the tree of entities, in the order of the scene file. In 2D, later ones with the same layer are drawn on top. Drag an entity to the edge between two others to change the order, onto the middle of another one to put it below that one, or onto the empty space to take it out. It stays where it is in the scene. Everything below an entity moves, turns and is deleted, copied and duplicated together with it. An entity cannot be put below itself. Blue names are made from a prefab.

**Inspector** shows the components of the selected entity. Hold the mouse on a number and drag to change it, or double click to type. If several entities are selected, a change applies to all that have the component. Right click a field name to go back to the default. Lists, such as tags, are written with commas. Below a `Script` you find the values of the script's `properties` table. With nothing selected, the panel shows the scene's preload list. In 3D scenes, units are shown in grey behind the names.

**Assets** lists the files in the asset manifest. Drag a texture, prefab, tilemap, sound, font or script into the scene, or an asset onto a matching field in the inspector. Double click a scene to open it. Right click a font and use **Fallback fonts** to choose fonts for letters that it does not have; the numbers show the order. **Import...** copies files into the project and gives each one an ID. A Tiled map brings its tileset images along, a `.gltf` model its data and pictures. **Remove from project...** removes the entry, not the file.

**Log** shows the messages of the engine and of `print` in scripts. **Profiler** shows how long the parts of a frame take.

You can drag panels by their tabs. **View > Reset layout** puts them back.

## 3D scenes

The view has its own camera, which is not the one of the game. See [keyboard and mouse](#keyboard-and-mouse) for how to move it. The round buttons in the upper corner look along an axis; the button below them switches the perspective off and on.

- **Handles.** With **Move**, **Turn** and **Scale** (W, E, R), the selected entity has coloured handles: red for x, green for y, blue for z. Small squares move along two axes, the white one in the middle moves in the plane of the picture or scales everything. With several entities, all of them follow, and the last one that was selected is the centre. X switches between the axes of the world and those of the entity.
- **Snap** uses steps, whose size is next to it. Moves along the axes of the world land on multiples of the step. Hold Alt for the opposite.
- **Signs** stand for things without a picture: cameras, lights, sounds, triggers, characters. Select one to see how far a light shines and what a camera sees. Green lines are colliders, yellow ones are sensors. You see those of the selection; **Colliders** shows all. The outline of a selected entity is orange, weaker for what is below it.
- **A click** on a prefab instance selects all of it, another click the part under the mouse. Clicks go through handles if you do not drag them.
- **Text and pictures on the screen** are drawn from the upper left corner of the view. The pink frame marks the size of the game's screen. Drag them as in 2D. If the game [fills windows of every shape](architecture.md#window-shapes) (**Other window shapes** in the project settings), the frame is the part that every player sees, and the field `anchor` of a thing says with which edge it moves.
- **View > Camera preview** shows or hides the small picture. It is what the selected camera sees, or else the game's camera.
- **Create > Physics > Character** makes an entity that walks and jumps, with a `body` below it that you can replace by a model. It uses the script `scripts/character`. If the project has none, the editor writes it, and adds the input `jump`, `move_x` and `move_z` when it is missing. Undo takes the entity away, not the script. The script finds the forward direction from the entity named `camera`.
- **New script...** makes a script that turns its entity slowly, as an example. In 2D scenes it is empty.
- The grid is drawn over things, also where they are in front of it.
- Models are shown in their rest pose, and an entity with a `NodeAttachment` at its own `Transform`. Both move when the game runs.

**In the asset browser** of a 3D project, a selected model, material or image has details at the right:

- *Models* turn when you drag their preview, and the wheel makes them larger. `scale` and `rotation` are stored in the manifest and count for all entities. Click an animation to play it.
- *Materials* are edited there. Changes are saved at once and seen everywhere. Ctrl+Z does not bring them back, but **Undo all changes** does, as long as the material stays selected. Drag a material onto an entity, or choose one for each material of a model in the inspector.
- *Images* are for materials and the sky. Their `usage` is guessed from words in the file name such as `normal` or `roughness`: check it. Drag an `.hdr` picture into the scene to use it as the sky. To use a picture for `Sprite`, right click it and choose **Use it for 2D pictures**.

If the computer has no usable graphics card, a 3D project is not opened, and the start screen shows the reason. If the card stops working while you edit, the editor ends and puts unsaved changes into `unsaved-scene.json` in the project folder.

## Text in other languages

Names, tags, texts and file names can be in any language, and are saved unchanged. The scene view shows a `Text` as the game does, with joined letters and the right direction.

The panels show Latin, Greek, Cyrillic, Bengali, Hindi, Arabic and Hebrew letters, but they put them one after the other, from left to right. There, Bengali, Hindi and Arabic may look unjoined, and Arabic and Hebrew run the wrong way. Only the look differs, not the saved text.

Chinese, Japanese and Korean letters come from a font of your system. If they appear as `?`, start the editor with `--font <file>`, or put a `.ttf`, `.otf` or `.ttc` file into the folder `fonts` of the editor's settings. This is `%APPDATA%\mazedorado\editor` on Windows, `~/Library/Application Support/mazedorado/editor` on macOS and `~/.local/share/mazedorado/editor` on Linux.

Asset IDs use only `a` to `z`, digits, `-` and `_`. A file with a name in another script gets an ID such as `textures/asset`, and a project a folder such as `game-1f3a90c2`.

## Prefabs

An instance stores only what differs from its prefab; those fields are blue in the inspector.

- **Apply** writes the values of this instance into the prefab file. All other instances follow, except for values of their own. Undo does not bring the old prefab file back.
- **Unlink** makes an ordinary entity with the same values.
- Everything below an entity belongs to its prefab. You can select the parts of an instance and change them; the changes are stored with the instance. To give a part another parent, unlink the instance first.
- What you put below an instance is stored in the scene, until you press **Apply**. A part that other scenes still change cannot be taken out of the prefab: a message names the scene.
- Right click a blue field to use the prefab's value again.

## Play mode

![The game running in the scene view](images/editor-play.png)

Click the picture to give the game the keyboard and mouse. If the game hides the pointer, Esc gives it back to you. It is also free while the game is paused. **Pause** (F6) stops the time and **Step** (F10) runs one step. The entity list and the inspector show the running game; the scene cannot be changed until you stop it.

## Keyboard and mouse

On a Mac, use Cmd instead of Ctrl.

| Input | Action |
|---|---|
| click, Ctrl+click | select, add to the selection |
| drag an entity | move it; hold Alt to switch snapping to the grid |
| drag on empty space, Shift+drag | select everything in a rectangle |
| right or middle button, drag | move the view |
| wheel | zoom |
| right click | menu |
| arrow keys | move the selection by one grid step, with Shift by 1 |
| F | look at the selection |
| G | show or hide the grid |
| F2, Del | rename, delete |
| Ctrl+D, Ctrl+C, Ctrl+X, Ctrl+V | duplicate, copy, cut, paste |
| Ctrl+Z, Ctrl+Y | undo, redo |
| Ctrl+N, Ctrl+O, Ctrl+S, Ctrl+Shift+S | new, open, save, save as |
| F5, F6, F10 | play or stop, pause, one step |

Different in 3D scenes:

| Input | Action |
|---|---|
| drag on empty space | select everything in a rectangle |
| right button, drag | look around |
| right button with W, A, S, D, Q, E | fly, with Shift faster; the wheel changes the speed |
| middle button, drag | move the view |
| Alt+drag | turn around the middle of the view |
| W, E, R | move, turn, scale |
| X | axes of the world or of the entity |
| arrow keys, Page up, Page down | move the selection by one step, with Shift by 0.1 metres |

## Help

The menu **Help** opens the folder `docs` beside the program and the same pages on the web. **About Mazedorado** shows the version and the graphics card; **Copy** puts both on the clipboard for a report about a problem. **Open the log folder** shows the folder of the editor's settings, where `log.txt` is. The log of a game that runs in `maze_player` is in the folder of that game.

## If something goes wrong

- *The project could not be opened*: the message names the file, entity and field. If only the start scene is broken, open another one with `--scene <id>`.
- *An asset name is red*: it is not in the project any more. Choose another one or import the file again.
- A change that the engine does not accept is refused with a message, and the scene stays as it was.

## Scripted sessions

For tests and screenshots, the editor can run without a person:

```
maze_editor <project> --frames <n> [--screenshot <file>] [--hidden]
maze_editor [project] --script <file> [--screenshot <file>] [--hidden] [--draw-every <n>] [--settings <folder>]
```

Such a session neither reads nor changes the settings of the user. `--settings` gives it a folder of its own.

`--draw-every` draws only every n-th frame and the screenshots. That helps on computers without a graphics card.

A script is a JSON list of steps. Without a project it begins on the start screen, where only `wait`, `mouse`, the mouse buttons, `wheel`, `key` and `text` work. Each takes at least one frame:

| Step | Meaning |
|---|---|
| `{"wait": 5}` | let 5 frames pass; use 10 at the start, while the panels are arranged |
| `{"mouse": [x, y]}`, `{"mouse_world": [x, y]}` | move the mouse to a place in the window, or to a position in the scene |
| `{"mouse_world": [x, y, z]}` | in a 3D scene, move the mouse to where this place is seen |
| `{"mouse_handle": "x"}`, `{"mouse_axis": "-z"}` | to a handle (`x`, `y`, `z`, `yz`, `zx`, `xy`, `view`, `all`) or a round axis button |
| `{"mouse_row": "name", "offset": [0, -8]}`, `{"mouse_asset": "models/car"}` | to a row of the entity list or the asset browser; `offset` in pixels from its middle |
| `{"click": "left"}`, `{"down": "left"}`, `{"up": "left"}`, `{"wheel": 1}` | mouse buttons and wheel |
| `{"key": "ctrl+z"}`, `{"text": "abc"}` | keyboard, for the editor |
| `{"ime_text": "abc"}` | text as an input method of the system sends it |
| `{"game_key": "Right", "pressed": true}` | keyboard, for the running game |
| `{"game_click": "left"}` | a click at the place of the mouse, for the running game |
| `{"close_window": true}` | press the window's close button |
| `{"screenshot": "a.png"}` | save a picture of this frame |
| `{"expect": {"entities": 3, "selection": ["a"], "positions": {"a": [0, 0]}}}` | stop with an error if this is not true. Also: `playing`, `paused`, `dirty`, `scene`, `fields`, `parents` (`{"name": "parent"}`) and `mouse_captured`. Three numbers are a place in the world in metres |
| `{"command": "place", "asset": "prefabs/coin", "position": [10, 20]}` | run a command without the mouse |

Commands: `create` (`entity`, `position`, `parent`), `place`, `select` (`name`), `set` (`component`, `field`, `value`), `add_component`, `delete`, `duplicate`, `save_prefab` (`name`), `apply_prefab`, `unlink_prefab`, `import` (`file`), `new_script` (`name`), `new_material` (`name`), `set_material` (`asset`), `select_asset` (`asset`), `new_scene` (`dimension`: `2d` or `3d`), `open_scene` (`scene`), `save`, `save_as` (`name`), `undo`, `redo`, `play`, `pause`, `resume`, `step`, `stop`, `view` (`center`, `zoom`; in 3D `position`, `target`), `gizmo` (`mode`: `move`, `turn` or `scale`; `local`), `lose_graphics`, `show` (`panel`) and `project_settings`.

Exit codes: 0 normal end, 1 the project could not be opened, 2 wrong command line or script file, 3 a step failed, 4 the graphics card stopped working.
