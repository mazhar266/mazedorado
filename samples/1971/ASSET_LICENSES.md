# Asset register

[assets.json](assets.json) lists the runtime files. [source/sources.json](source/sources.json) records page, authors, licence, original download URLs, file sizes and MD5 values of all 43 scans from Poly Haven and ambientCG. Names below refer to stems in the corresponding asset folders. [source/check.py](source/check.py) tests that the files exist and that nothing without a record is named.

## External material

Poly Haven ([licence](https://polyhaven.com/license)) and ambientCG ([licence](https://docs.ambientcg.com/license/)) give these away under CC0. Attribution is optional and given gladly. [fetch.py](source/fetch.py) compares each original with the size and MD5 of the record.

### Surfaces

Each surface has three pictures: colour, `_normal`, and `_packed` with occlusion, roughness and height. fetch.py makes them smaller (256 to 2048 pixels), changes light and saturation of the colour where the table `tones` says so, puts the three grey pictures into one, and saves JPG. [surfaces.py](source/surfaces.py) tints and scales them.

| Images | Source and author |
|---|---|
| grass004 | [Grass004](https://ambientcg.com/a/Grass004) by Lennart Demes |
| ground051 | [Ground051](https://ambientcg.com/a/Ground051) by Lennart Demes |
| bamboo_wall | [Bamboo Wall](https://polyhaven.com/a/bamboo_wall) by Amal Kumar |
| bamboo_wall_02 | [Bamboo Wall 02](https://polyhaven.com/a/bamboo_wall_02) by Amal Kumar |
| bamboo_wall_03 | [Bamboo Wall 03](https://polyhaven.com/a/bamboo_wall_03) by Amal Kumar |
| bark_brown_02 | [Bark Brown 02](https://polyhaven.com/a/bark_brown_02) by Rob Tuytel |
| bark_willow | [Bark Willow](https://polyhaven.com/a/bark_willow) by Dario Barresi (processing), Dimitrios Savva (photography) |
| brown_mud_leaves_01 | [Brown Mud Leaves 01](https://polyhaven.com/a/brown_mud_leaves_01) by Rob Tuytel |
| clay_floor_001 | [Clay Floor 001](https://polyhaven.com/a/clay_floor_001) by Dimitrios Savva (photography), Rico Cilliers (processing) |
| clay_plaster | [Clay Plaster](https://polyhaven.com/a/clay_plaster) by Amal Kumar |
| distressed_painted_planks | [Distressed Painted Planks](https://polyhaven.com/a/distressed_painted_planks) by Rob Tuytel |
| hessian_230 | [Hessian 230](https://polyhaven.com/a/hessian_230) by colormass (photography), Rico Cilliers (processing) |
| palm_bark | [Palm Bark](https://polyhaven.com/a/palm_bark) by Charlotte Baglioni |
| rocky_gravel | [Rocky Gravel](https://polyhaven.com/a/rocky_gravel) by Dario Barresi (processing), Dimitrios Savva (photography) |
| rough_plaster_broken | [Rough Plaster Broken](https://polyhaven.com/a/rough_plaster_broken) by Rob Tuytel |
| rust_coarse_01 | [Rust Coarse 01](https://polyhaven.com/a/rust_coarse_01) by Dimitrios Savva (photography), Rico Cilliers (processing) |
| rusty_corrugated_iron | [Rusty Corrugated Iron](https://polyhaven.com/a/rusty_corrugated_iron) by Charlotte Baglioni |
| rusty_metal_04 | [Rusty Metal 04](https://polyhaven.com/a/rusty_metal_04) by Amal Kumar |
| thatch_roof_angled | [Thatch Roof Angled](https://polyhaven.com/a/thatch_roof_angled) by Rob Tuytel (processing), Dimitrios Savva (photography) |
| weathered_planks | [Weathered Planks](https://polyhaven.com/a/weathered_planks) by Dario Barresi (processing), Dimitrios Savva (photography) |
| worn_corrugated_iron | [Worn Corrugated Iron](https://polyhaven.com/a/worn_corrugated_iron) by Jenelle van Heerden (processing), Dimitrios Savva (photography) |
| worn_mossy_plasterwall | [Worn Mossy Plasterwall](https://polyhaven.com/a/worn_mossy_plasterwall) by Amal Kumar |

### Small models

[scans.py](source/scans.py) reduces the triangles, makes the pictures smaller (`scan_*`), and writes the plants in three levels of detail. The flame of the lantern is ours.

| Models | Source and author |
|---|---|
| lantern | [Lantern 01](https://polyhaven.com/a/Lantern_01) by Rajil Jose Macatangay |
| arum | [Anthurium Botany 01](https://polyhaven.com/a/anthurium_botany_01) by Rob Tuytel (scanning), Rico Cilliers (modeling) |
| brass_pot | [Brass Pot 02](https://polyhaven.com/a/brass_pot_02) by Rico Cilliers |
| fern | [Fern 02](https://polyhaven.com/a/fern_02) by Rob Tuytel (scanning), Rico Cilliers (modeling) |
| nettle | [Nettle Plant](https://polyhaven.com/a/nettle_plant) by Rob Tuytel (photography), Rico Cilliers (modeling) |
| weed | [Weed Plant 02](https://polyhaven.com/a/weed_plant_02) by Rob Tuytel (photography), Rico Cilliers (modeling) |
| basket_wide | [Wicker Basket 01](https://polyhaven.com/a/wicker_basket_01) by Kuutti Siitonen |
| basket_lid | [Wicker Basket 02](https://polyhaven.com/a/wicker_basket_02) by Kuutti Siitonen |
| bowl | [Wooden Bowl 01](https://polyhaven.com/a/wooden_bowl_01) by Oliver Harries |
| stool | [Wooden Stool 01](https://polyhaven.com/a/wooden_stool_01) by Kuutti Siitonen |

### Single leaves and bamboo

From these atlases by Lennart Demes (ambientCG, CC0) [leaves.py](source/leaves.py) cuts single leaves and lays them on twigs, fronds and grass tufts, each with its own angle, shade and tilt; [patterns.py](source/patterns.py) cuts one stem from the bamboo and paints joints and bloom on it. The atlases are not in the game, only the new pictures: [Bamboo001A](https://ambientcg.com/a/Bamboo001A), [Foliage001](https://ambientcg.com/a/Foliage001), [Foliage002](https://ambientcg.com/a/Foliage002), [Foliage006](https://ambientcg.com/a/Foliage006), [LeafSet009](https://ambientcg.com/a/LeafSet009), [LeafSet013](https://ambientcg.com/a/LeafSet013), [LeafSet014](https://ambientcg.com/a/LeafSet014), [LeafSet018](https://ambientcg.com/a/LeafSet018), [LeafSet022](https://ambientcg.com/a/LeafSet022), [LeafSet023](https://ambientcg.com/a/LeafSet023), [LeafSet024](https://ambientcg.com/a/LeafSet024).

### Sound and type

- **sounds/birds.ogg** comes from TinyWorlds' [Forest Ambience](https://opengameart.org/content/forest-ambience), CC0. Copied unmodified from the repository's Kadamati sample. No credit requirement or additional redistribution restrictions.
- **Noto Sans Regular and Bold, Noto Serif Bold, Noto Sans Bengali Regular and Bold** are unmodified Google Noto fonts from Debian's [fonts-noto-core](https://packages.debian.org/stable/fonts/fonts-noto-core), [upstream](https://github.com/googlefonts/noto-fonts). SIL OFL 1.1. Keep the copyright and license in [fonts/NOTICE.txt](fonts/NOTICE.txt) with redistributed fonts. Do not sell the fonts on their own. Font derivatives remain under the OFL and must respect reserved names.

### People: bodies, skin and motions

| Used for | Source, author and licence | Processing |
|---|---|---|
| Bodies, faces, joint weights of all people (models/people_*) | [MakeHuman](https://github.com/makehumancommunity/makehuman) at commit a8bc2d5: base mesh, shape targets, skeleton and weights from `makehuman/data`. Copyright Data Collection AB, Joel Palmius and Jonas Hauquier, released as [CC0](https://github.com/makehumancommunity/makehuman/blob/master/LICENSE.ASSETS.md) | [people_human.py](source/people_human.py) mixes the targets to thirteen invented persons and reduces the skeleton to 75 joints. None of MakeHuman's program code (AGPL) is used. |
| Skin photographs (young, middleage and old skins), eyes (high-poly, brown_eye), eyelashes01, outlines of eyebrow001, 004 and 008 to 011, cut of shirts and trousers (male_casualsuit01, 03, 06), shoes03 | [MakeHuman system assets, CC0 pack](https://files.makehumancommunity.org/asset_packs/makehuman_system_assets/makehuman_system_assets_cc0.zip), CC0; each file used says so in its header | [people_skin.py](source/people_skin.py) blends and repaints the skin for each person: tone, redness, beard shadow, wrinkles, pores, roughness. [people_wear.py](source/people_wear.py) refits the clothes, changes their length and paints them again. |
| Motions (models/people_motion*.glb) | [Mesh2Motion](https://github.com/scottpetrovic/mesh2motion-app) by Scott Petrovic and contributors at commit 342da14, human animations, CC0 | [people_motion.py](source/people_motion.py) and [people_moves.py](source/people_moves.py) take them over to our skeleton, straighten the knees, fit the steps to the speeds of the game, put the rifle into both hands and add the movement of skirts and loose cloth. Reading, swimming with a rifle, the stick, reloading, aiming and all faces are made here. |

[people_fetch.py](source/people_fetch.py) loads these sources at fixed versions. All faces and persons are invented.

## Original sample material

The following groups are supplied with the sample under the [GPL v3](LICENSE), the licence of this game. Keep applicable notices and provide corresponding source when distributing the covered program. Source files are local unless linked. There is no third-party stock license for the generated work.

| Files | Origin and processing |
|---|---|
| Lungi, sari, gamcha, veil, caps, belts, bag, hair, moustaches, rifle, carbine, umbrella and register of the people | [people.py](source/people.py) with [people_cloth.py](source/people_cloth.py) (cloth simulation), [people_wear.py](source/people_wear.py), [people_hair.py](source/people_hair.py) and [people_arms.py](source/people_arms.py). Original geometry and pictures. The weapons show the general form of their time and copy no maker's model or marks. |
| Buildings (school, clinic, market, station, mosque, huts, homes, kitchen, shed) | [houses.py](source/houses.py). Original geometry with baked shade, on the surfaces above. |
| Boats, jetty, track, bridge, signal, carts, stalls, tube well, bicycle, nets, haystack, jars, luggage, fallen basket, umbrella, stove and other things, egrets, hens, ducks, dog | [things.py](source/things.py). Original geometry. |
| Trees, palms, bamboo, banana, crops, grass, reeds, water plants (also `set_*`, `bank_*`) | [plants.py](source/plants.py). Original geometry, grown by a program, with the leaf pictures above. |
| land, bank, materials and scene | [land.py](source/land.py), [layout.py](source/layout.py), [surfaces.py](source/surfaces.py), [build.py](source/build.py). Own heights, masks, seeded places. |
| board, ledger, page, net, grain, limewash, weave, notice_*, drawings, sign_*, track_cart, track_feet | [patterns.py](source/patterns.py). Original pictures; lettering in Noto. The children's drawings and the notices are ours and name no real person. |
| limewash_old | [patterns.py](source/patterns.py). Our stains and tints on the fine structure of worn_mossy_plasterwall, see above. |
| chart, ui_* | [interface.py](source/interface.py). Original ink map on folded paper, key and pad symbols, ornament, shades. |
| trees_far | Pictures of our own trees from several sides, drawn by [views.py](source/views.py). |
| action, boat, cloth, hit, insects, mud, rain, report, river, select, splash, step, thunder, wind, wood | [Audio builder](source/audio.py). Original filtered noise, tones, envelopes, delays and Vorbis encoding. |
| images/landing.png | OpenAI ImageGen, original output for this sample. A man in indigo with a red checked gamcha watches a covered boat on a rainy Bengal river. Used as delivered with separate UI text. |
| sounds/crossing.ogg | OpenAI Sound, instrumental composition generated for this project. Faded ending and Vorbis transcode. |
| sounds/rafiq1–6.ogg and amina1–6.ogg | OpenAI Sound, two purpose-made fictional voices, original [dialogue](scripts/story.lua). Clipped into eight-second lines, gain adjusted, short edge fades, mono Vorbis. |

The generated theme and performances have no public asset URLs. The runtime files are included directly. No external credit was requested for these outputs. The saved voices, private workspace metadata and tool-specific master files are outside the sample. This register makes no grant of access to the voice profiles. There are no borrowed character likenesses, commercial game assets or archival recordings.
