# Skyhop · Sunbell Ridge

The movement, collectibles and bell objective take inspiration from [Pip’s Skyhop](https://pips-skyhop.netlify.app/). The course, pilot, props, interface and sound effects were made for this Mazedorado sample by Mazhar Ahmed with ChatGPT. The sample has the [GNU General Public License, version 3](LICENSE).

## Sources

- [Lilita One](https://github.com/google/fonts/tree/main/ofl/lilitaone) by Juan Montoreano. See the [SIL Open Font License](fonts/OFL.txt).
- [Forest Ambience](https://opengameart.org/content/forest-ambience) by TinyWorlds, CC0. The recording in `sounds/birds.ogg` comes from [Kadamati Rally](../kadamati/CREDITS.md).
- [Sky backdrop](images/sky.png) generated with the built-in ImageGen tool using this prompt.

> A panoramic 16:9 storybook game sky backdrop. Endless sea of soft sunlit peach and ivory clouds below a luminous turquoise sky. On the far left and right margins, distant vertical alpine rock spires with tiny terracotta-roofed villages, cypresses and silver waterfalls disappearing into mist. Open airy middle. Horizon at the upper third, looking slightly down from very high above the clouds. Painterly animated film scenery, soft atmospheric depth, cheerful warm morning light from upper left, lavender blue shadows. No foreground, characters, balloons, text or UI.

## Rebuilding the assets

The player uses the files in this folder directly. To regenerate them, run these commands from `samples/skyhop` with Python, NumPy and Pillow. The model generator uses [Kadamati’s geometry library](../kadamati/source/kit.py).

```sh
python3 source/models.py
python3 source/effects.py
python3 source/course.py
```

The last command overwrites `scenes/ridge.json`, `prefabs/pilot.json` and `assets.json`. Keep any edits to those files before running it.
