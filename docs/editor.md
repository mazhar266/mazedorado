# Editor

`maze_editor` makes and changes the same project folders that `maze_player` runs. Everything it writes is described in [architecture.md](architecture.md), so you can also edit the files by hand.

```
maze_editor [project folder] [--scene <id>] [--size <w>x<h>] [--font <file>]
```

Without a folder, it shows a start screen where you open a project or make a new one. A new project has one scene with a camera, and input for moving, `jump` and `fire`.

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

## Panels

**Scene** shows the scene while you edit and the game while it runs. The blue frame is what a camera shows. Green outlines are colliders, yellow ones are sensors. A diamond marks an entity that draws nothing. Things in screen space, such as a score, are drawn from the top left corner of the panel; the pink frame marks the size of the game's screen.

**Entities** lists the entities in the order of the scene file. Drag one to change the order: with the same layer, later ones are drawn on top. Blue names are made from a prefab.

**Inspector** shows the components of the selected entity. Hold the mouse on a number and drag to change it, or double click to type. If several entities are selected, a change applies to all that have the component. Right click a field name to go back to the default. Lists, such as tags, are written with commas. Below a `Script` you find the values of the script's `properties` table. With nothing selected, the panel shows the scene's preload list.

**Assets** lists the files in the asset manifest. Drag a texture, prefab, tilemap, sound, font or script into the scene, or an asset onto a matching field in the inspector. Double click a scene to open it. Right click a font and use **Fallback fonts** to choose fonts for letters that it does not have; the numbers show the order. **Import...** copies files into the project and gives each one an ID. A Tiled map brings its tileset images along. **Remove from project...** removes the entry, not the file.

**Log** shows the messages of the engine and of `print` in scripts. **Profiler** shows how long the parts of a frame take.

You can drag panels by their tabs. **View > Reset layout** puts them back.

## Text in other languages

Names, tags, texts and file names can be in any language, and are saved unchanged. The scene view shows a `Text` as the game does, with joined letters and the right direction.

The panels show Latin, Greek, Cyrillic, Bengali, Hindi, Arabic and Hebrew letters, but they put them one after the other, from left to right. There, Bengali, Hindi and Arabic may look unjoined, and Arabic and Hebrew run the wrong way. Only the look differs, not the saved text.

Chinese, Japanese and Korean letters come from a font of your system. If they appear as `?`, start the editor with `--font <file>`, or put a `.ttf`, `.otf` or `.ttc` file into the folder `fonts` of the editor's settings. This is `%APPDATA%\mazedorado\editor` on Windows, `~/Library/Application Support/mazedorado/editor` on macOS and `~/.local/share/mazedorado/editor` on Linux.

Asset IDs use only `a` to `z`, digits, `-` and `_`. A file with a name in another script gets an ID such as `textures/asset`, and a project a folder such as `game-1f3a90c2`.

## Prefabs

An instance stores only what differs from its prefab; those fields are blue in the inspector.

- **Apply** writes the values of this instance into the prefab file. All other instances follow, except for values of their own. Undo does not bring the old prefab file back.
- **Unlink** makes an ordinary entity with the same values.
- Right click a blue field to use the prefab's value again.

## Play mode

![The game running in the scene view](images/editor-play.png)

Click the picture to give the game the keyboard and mouse. **Pause** (F6) stops the time and **Step** (F10) runs one step. The entity list and the inspector show the running game; the scene cannot be changed until you stop it.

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

## If something goes wrong

- *The project could not be opened*: the message names the file, entity and field. If only the start scene is broken, open another one with `--scene <id>`.
- *An asset name is red*: it is not in the project any more. Choose another one or import the file again.
- A change that the engine does not accept is refused with a message, and the scene stays as it was.

## Scripted sessions

For tests and screenshots, the editor can run without a person:

```
maze_editor <project> --frames <n> [--screenshot <file>] [--hidden]
maze_editor [project] --script <file> [--screenshot <file>] [--hidden]
```

A script is a JSON list of steps. Without a project it begins on the start screen, where only `wait`, `mouse`, the mouse buttons, `wheel`, `key` and `text` work. Each takes at least one frame:

| Step | Meaning |
|---|---|
| `{"wait": 5}` | let 5 frames pass; use 10 at the start, while the panels are arranged |
| `{"mouse": [x, y]}`, `{"mouse_world": [x, y]}` | move the mouse to a place in the window, or to a position in the scene |
| `{"click": "left"}`, `{"down": "left"}`, `{"up": "left"}`, `{"wheel": 1}` | mouse buttons and wheel |
| `{"key": "ctrl+z"}`, `{"text": "abc"}` | keyboard, for the editor |
| `{"ime_text": "abc"}` | text as an input method of the system sends it |
| `{"game_key": "Right", "pressed": true}` | keyboard, for the running game |
| `{"close_window": true}` | press the window's close button |
| `{"screenshot": "a.png"}` | save a picture of this frame |
| `{"expect": {"entities": 3, "selection": ["a"], "positions": {"a": [0, 0]}}}` | stop with an error if this is not true. Also: `playing`, `paused`, `dirty`, `scene`, `fields` |
| `{"command": "place", "asset": "prefabs/coin", "position": [10, 20]}` | run a command without the mouse |

Commands: `create` (`entity`, `position`), `place`, `select` (`name`), `set` (`component`, `field`, `value`), `add_component`, `delete`, `duplicate`, `save_prefab` (`name`), `import` (`file`), `new_script` (`name`), `new_scene`, `open_scene` (`scene`), `save`, `save_as` (`name`), `undo`, `redo`, `play`, `pause`, `resume`, `step`, `stop`, `view` (`center`, `zoom`), `show` (`panel`) and `project_settings`.

Exit codes: 0 normal end, 1 the project could not be opened, 2 wrong command line or script file, 3 a step failed.
