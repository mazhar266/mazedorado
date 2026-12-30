*১৯৭১ — শেষ নৌকা.* A single-player game in a fictional Bengali village in August 1971. You are Rafiq, who helps a teacher to bring three families to a boat. It is one complete mission of about 10 to 15 minutes. It shows people who flee from a war, and combat without cruel detail.

![Rafiq and a family on the way through the village](images/sample-1971-family.jpg)

## Start it

| You have | Start |
|---|---|
| Package on Linux | `./play-1971.sh` |
| Package on Windows | `play-1971.bat` |
| Package on macOS | `play-1971.command`, after the step with `xattr` in `START-HERE.txt` |
| Your own build | `./build/release/bin/maze_player samples/1971` |

The menus are in Bangla. Press **L** in a menu for English. The voices stay in Bangla, with subtitles.

## Controls

| Action | Keyboard and mouse | Gamepad |
|---|---|---|
| Move and look | WASD and mouse, or arrow keys | Left and right stick |
| Follow the route | Hold F and W | Hold the right stick button and push the left stick forward |
| Use, talk, take | E | North button |
| Sprint | Hold Shift | Left stick button |
| Jump, climb over | Space | South button |
| Crouch, lie down | C, Z | East button, D-pad down |
| Aim, fire | Right and left mouse button | Left and right trigger |
| Reload, other weapon | R, Q | West button, right bumper |
| Other shoulder | V | Left bumper |
| Map, pause | Hold Tab, Escape | Back, Start |
| Skip a scene | Enter | Start |

Under **Settings** you can change difficulty, camera shake, mouse speed, size of the subtitles, sound and graphics.

## Graphics

Start with **Medium**. If the game is not smooth, choose **Low**; if it is very smooth, try **High**.

| Quality | What it does |
|---|---|
| Low | No mist with light beams, no reflections and no depth of field; plants are drawn less far |
| Medium | All effects in a simple form; the 3D picture is drawn at 0.62 of the width and height and then enlarged |
| High, Ultra, Cinematic | Larger pictures, finer shadows, longer distances. They need a fast graphics card and more memory |

One command measures the speed on your computer and writes a report. It needs Python 3.9 or newer:

```bash
python3 samples/1971/source/benchmark.py
```

[The benchmark page](repo:samples/1971/BENCHMARK.md) explains the numbers and has a way without Python.

## Good to know

- Let the families catch up before you take the attendance.
- An optional letter lies west of the school.
- The voices are synthetic and were not yet reviewed by native speakers.
- [Known limits](repo:samples/1971/README.md#known-limits) lists what is not right yet.

## How it is made

The game is data and Lua, like every sample. The people start from MakeHuman and their movements from Mesh2Motion, both free to use (CC0); scripts in `samples/1971/source` build the models, the village and the pictures.

| Document | About |
|---|---|
| [Design](repo:samples/1971/DESIGN.md) | The mission, step by step |
| [Technical architecture](repo:samples/1971/ARCHITECTURE.md) | Scripts, scenes, and how to make the files again |
| [Historical references](repo:samples/1971/HISTORICAL_REFERENCES.md) | What is history and what is invented |
| [Asset register](repo:samples/1971/ASSET_LICENSES.md) and [credits](repo:samples/1971/CREDITS.md) | Where each file comes from |
| [Roadmap of the game](repo:samples/1971/ROADMAP.md) | What could come next |

The engine parts that the game uses are open to every project: [bodies on top of animations](Components-3D#bodies-on-top-of-animations), [weather](Components-3D#weather), [water](Components-3D#water) and [land, plants, weather and water](Engine-Guide#land-plants-weather-and-water).
