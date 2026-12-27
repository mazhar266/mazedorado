# Origin of the files

Everything here is public domain (CC0 1.0): it may be used, changed and passed on, also in products that are sold. Naming the authors is not required; this is a thank-you to them.

## Made for this game

All models, materials, pictures, the land, and these sounds were made for this game with the scripts in [`source`](source). They have the licence CC0 too.

`sounds/`: `alert.ogg`, `beam.ogg`, `breath.ogg`, `chime_small.ogg`, `chime_stage.ogg`, `cold.ogg`, `gust.ogg`, `ignite.ogg`, `purr.ogg`, `tower_bell.ogg`, `tower_bell_high.ogg`. In `music/`: `wind.ogg`

To make them again (needs Python with numpy and Pillow, and ffmpeg):

```
cd source
python3 make_models.py && python3 make_land.py && python3 make_images.py && python3 make_sounds.py && python3 make_level.py
```

`make_level.py` also writes the prefabs, the scene and `assets.json`. Changes made in the editor are lost then.

## Music

| File | Author | Source |
|---|---|---|
| `music/village_of_snow.ogg` | zesona | [Village of Snow](https://opengameart.org/content/village-of-snow) |
| `music/november_snow.ogg` | cynicmusic, The Cynic Project (cynicmusic.com, pixelsphere.org) | [November Snow](https://opengameart.org/content/november-snow) |
| `music/at_home.ogg` | Wolfgang_ | [At Home - Orchestral](https://opengameart.org/content/at-home-orchestral) |

## Sounds

| Files in `sounds/` | Author | Source |
|---|---|---|
| `step_1.ogg`, `step_2.ogg`, `step_3.ogg`, `step_4.ogg`, `land.ogg` | Corsica_S, cut by Iwan Gabovitch (qubodup) | [42 Snow and Gravel Footsteps](https://opengameart.org/content/42-snow-and-gravel-footsteps) |
| `jump.ogg`, `wood_step.ogg`, `water.ogg` | rubberduck | [100 CC0 SFX #2](https://opengameart.org/content/100-cc0-sfx-2) |
| `clank.ogg`, `hurt.ogg`, `put_down.ogg`, `gate.ogg`, `mirror.ogg` | rubberduck | [100 CC0 SFX](https://opengameart.org/content/100-cc0-sfx) |
| `pick_up.ogg`, `ratchet.ogg`, `plate.ogg` | rubberduck | [80 CC0 RPG SFX](https://opengameart.org/content/80-cc0-rpg-sfx) |
| `splash.ogg` | rubberduck | [40 CC0 water / splash / slime SFX](https://opengameart.org/content/40-cc0-water-splash-slime-sfx) |
| `bump.ogg` | rubberduck | [75 CC0 breaking / falling / hit sfx](https://opengameart.org/content/75-cc0-breaking-falling-hit-sfx) |
| `machine.ogg` | rubberduck | [30 CC0 SFX loops](https://opengameart.org/content/30-cc0-sfx-loops) |
| `steam.ogg` | bart | [Steam release sounds](https://opengameart.org/content/steam-release-sounds) |
| `ice_crack.ogg`, `ice_break.ogg` | IgnasD | [Ice breaking/shattering](https://opengameart.org/content/ice-breakingshattering) |
| `fire.ogg` | PagDev | [Fireplace Sound loop](https://opengameart.org/content/fireplace-sound-loop) |
| `menu_move.ogg`, `menu_choose.ogg` | Kenney (kenney.nl) | [Interface Sounds](https://opengameart.org/content/interface-sounds) |

The recordings were cut, made louder or quieter and saved as Ogg Vorbis.

## Fonts

*Scabber* and *Jupiteroid* by GGBotNet, from [GGBotNet Fonts CC0](https://opengameart.org/content/ggbotnet-fonts-cc0-all-in-1). The licence is in [`fonts/CC0-LICENSE.txt`](fonts/CC0-LICENSE.txt).

The licence of each page was checked on 26 December 2026.
