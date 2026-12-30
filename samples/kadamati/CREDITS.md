# Origin of the files

*Kadamati Rally* is an original game. The hills, the stage, the car, its liveries and all names are made up. *Kada* and *mati* are the Bengali words for mud and earth; the liveries have the Bengali names of birds.

## From the project of Mazhar Ahmed

This game is built on [Sega-Rally-Demo](https://github.com/mazhar266/Sega-Rally-Demo), a project of Mazhar Ahmed for the Godot engine. From it come:

| Here | There |
|---|---|
| The way the car drives: engine force, drag, grip of each surface, handbrake, slopes, the body on four springs (`scripts/car.lua`) | `scripts/car.gd`; written again in Lua, with a gearbox, jumps and a slide of its own |
| The chase and hood camera, the times of the day, the sounds that follow speed and slide | `camera_rig.gd`, `config.gd`, `rally_audio.gd`; the ideas, not the code |
| Grain of the gravel and blades of grass in `images/road_*.jpg` and `images/grass_ground*.jpg` | `ground_albedo.png`, `grass_albedo.png`, `grass_normal.png` |
| `images/leaves.png`, `palm_leaf.png`, `bark.png`, `bark_grey.jpg`, `barrier.png`, `chevron.png`, `checker.png`, `smoke.png`, `splash.png`, `tea.jpg` (made of the leaves) | `bush.png`, `frond.png`, `bark_map.png`, `barrier.png`, `chevron.png`, `checker.png`, `smoke.png`, `splash.png` |
| Shape of the rocks, the palm trunk and the palm leaf in `models/rock_*.glb`, `palm_*.glb`, `betel.glb` | `rock.glb`, `palm_trunk.glb`, `palm_frond.glb` |
| `sounds/pop_1.ogg` to `pop_4.ogg`, and the noise in `engine_*.wav`, `gravel.wav`, `mud.wav`, `grass.wav`, `water.wav`, `slide.wav`, `wind.wav` | `pop_0.wav` to `pop_3.wav`, `noise_loop.wav` |

Mazhar Ahmed generated these files with AI for that project, so they were not taken from anyone else's work. The parts used here have the licence of this repository. The project's cars, liveries, banners, tyres and stage are not used here.

## Made for this game

The stage and the land, the car and its liveries, the houses, people, trees, tea, bamboo and signs, the skies, all other pictures and materials, the engine and the signals. The scripts in [`source`](source) make them. To make them again (needs Python with numpy and Pillow, and ffmpeg):

```
cd source
P=path/to/Sega-Rally-Demo
python3 make_ground.py $P && python3 make_images.py && python3 make_car.py && python3 make_props.py $P
python3 make_sounds.py $P && python3 make_land.py && python3 make_level.py
```

`make_level.py` also writes the prefabs, the materials, the scene, `scripts/stage.lua` and `assets.json`. Changes made in the editor are lost then. The road itself is a short list of straights and bends in `road.py`.

## Music, sounds and font from others

All are public domain (CC0 1.0). The licence of each page was checked on 29 December 2026.

| File | Author | Source |
|---|---|---|
| `music/title.ogg` (the first two minutes) | Zane Little Music | [Detour](https://opengameart.org/content/detour) |
| `music/drive.ogg` | Zane Little Music | [Freeway Fumes](https://opengameart.org/content/freeway-fumes) |
| `sounds/birds.ogg` | TinyWorlds | [Forest Ambience](https://opengameart.org/content/forest-ambience) |
| `sounds/crickets.ogg` | Wolfgang_ | [Crickets Ambient Noise (loopable)](https://opengameart.org/content/crickets-ambient-noise-loopable) |
| `sounds/crash.ogg`, `sounds/knock.ogg` | rubberduck | [100 CC0 SFX](https://opengameart.org/content/100-cc0-sfx) and [100 CC0 SFX #2](https://opengameart.org/content/100-cc0-sfx-2) |
| `fonts/jupiteroid-bold.ttf` | GGBotNet | [GGBotNet Fonts CC0](https://opengameart.org/content/ggbotnet-fonts-cc0-all-in-1), licence in [`fonts/CC0-LICENSE.txt`](fonts/CC0-LICENSE.txt) |

The recordings were cut, made louder or quieter, mixed and saved as Ogg Vorbis.
