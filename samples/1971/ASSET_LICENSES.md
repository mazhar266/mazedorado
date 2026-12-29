# Asset register

[assets.json](assets.json) lists the runtime files. [source/sources.json](source/sources.json) records the exact original download URLs, authors, file sizes and MD5 values for all ten Poly Haven images. Names below refer to stems in the corresponding asset folders.

## External material

Poly Haven distributes these under [CC0](https://polyhaven.com/license). Attribution is optional. No additional redistribution conditions apply to the CC0 files. The importer verifies each 1K file against the provider metadata, validates image structure and gives it a local name. Bytes are unchanged. Materials apply tint, surface parameters, UV scaling and OpenGL normal maps in the game.

| Local image | Source and author |
|---|---|
| brown_mud, brown_mud_normal | [Brown Mud](https://polyhaven.com/a/brown_mud) by Rob Tuytel |
| grass_ground | [Grass Ground](https://polyhaven.com/a/grass_ground) by Charlotte Baglioni |
| dark_planks | [Dark Planks](https://polyhaven.com/a/dark_planks) by Rob Tuytel |
| clay_plaster | [Clay Plaster](https://polyhaven.com/a/clay_plaster) by Amal Kumar |
| reed_roof_03 | [Reed Roof 03](https://polyhaven.com/a/reed_roof_03) by Rob Tuytel |
| worn_corrugated_iron, worn_corrugated_iron_normal | [Worn Corrugated Iron](https://polyhaven.com/a/worn_corrugated_iron) photographed by Dimitrios Savva and processed by Jenelle van Heerden |
| bark_willow | [Bark Willow](https://polyhaven.com/a/bark_willow) photographed by Dimitrios Savva and processed by Dario Barresi |
| overcast_soil_puresky | [Overcast Soil](https://polyhaven.com/a/overcast_soil_puresky) by Sergej Majboroda with sky edits by Jarod Guest |

- **sounds/birds.ogg** comes from TinyWorlds' [Forest Ambience](https://opengameart.org/content/forest-ambience), CC0. Copied unmodified from the repository's Kadamati sample. No credit requirement or additional redistribution restrictions.
- **Noto Sans Regular and Bold, Noto Serif Bold, Noto Sans Bengali Regular and Bold** are unmodified Google Noto fonts from Debian's [fonts-noto-core](https://packages.debian.org/stable/fonts/fonts-noto-core), [upstream](https://github.com/googlefonts/noto-fonts). SIL OFL 1.1. Keep the copyright and license in [fonts/NOTICE.txt](fonts/NOTICE.txt) with redistributed fonts. Do not sell the fonts on their own. Font derivatives remain under the OFL and must respect reserved names.

## Original sample material

The following groups are supplied with the sample under the repository's [GPL v3](../../LICENSE). Keep applicable notices and provide corresponding source when distributing the covered program. Source files are local unless linked. There is no third-party stock license for the generated work.

| Files | Origin and processing |
|---|---|
| All models, rigs and animation tracks | Sample-specific [character builder](source/characters.py) and [village builder](source/village.py), using [geometry](source/geometry.py) and the existing [Kadamati kit](../kadamati/source/kit.py). Welded mesh vertices, quantized normals, generated joint keys and per-material glTF primitives. |
| materials, land, river, paths and scene | [Geometry](source/geometry.py) and [scene builder](source/build.py). Seeded layout, vertex colors, indexed meshes and material overrides. |
| foliage, palm, grass, paddy, gamcha, weave, ripple, chart, page, sign_* | [Pattern generator](source/patterns.py). Original RGBA masks, cloth, normals, paper and Noto lettering. |
| action, boat, cloth, hit, insects, mud, rain, report, river, select, splash, step, thunder, wind, wood | [Audio builder](source/audio.py). Original filtered noise, tones, envelopes, delays and Vorbis encoding. |
| images/landing.png | OpenAI ImageGen, original output for this sample. A man in indigo with a red checked gamcha watches a covered boat on a rainy Bengal river. Used as delivered with separate UI text. |
| sounds/crossing.ogg | OpenAI Sound, instrumental composition generated for this project. Faded ending and Vorbis transcode. |
| sounds/rafiq1–6.ogg and amina1–6.ogg | OpenAI Sound, two purpose-made fictional voices, original [dialogue](scripts/story.lua). Clipped into eight-second lines, gain adjusted, short edge fades, mono Vorbis. |

The generated illustration, theme and performances have no public asset URLs. The runtime files are included directly. No external credit was requested for these outputs. The saved voices, private workspace metadata and tool-specific master files are outside the sample. This register makes no grant of access to the voice profiles. There are no borrowed character likenesses, commercial game assets or archival recordings.
