# Native architecture

## Runtime

Mazedorado owns the render loop, native input, graphics backend, Jolt physics, text shaping, audio mixer, animation sampling and save I/O. There is no browser build. [project.json](project.json) names the actions, axes and initial scene. [assets.json](assets.json) maps stable identifiers to the files.

| Module in scripts | Responsibility |
|---|---|
| stage | Scene references, pause-aware updates and post-physics camera |
| mission, story | Checkpoints, events, objective paths, patrol layouts and bilingual dialogue |
| navigation, cast | Road waypoints, local steering, threat awareness, companion and evacuation |
| body | How people move and look: turns what the rules say (idle, walk, aim, crouch) into motions, steps, aiming, eyes, expressions and moving lips |
| controller | Jolt capsule velocity, guided walk around obstacles, stances, stamina, pose blending, soft collision-aware shoulder camera and combat |
| weather | The sky of each beat: sun, clouds, fog, grading, rain, wetness, lamps, far lightning, drops from the eaves, fireflies |
| life | What moves without being asked: a flock of egrets, hens in the yards, ducks on the pond, boats at their ropes that follow the waves. It follows from the time alone and takes nothing from `math.random`, so recorded games stay as they are |
| sound | Sound layers, spatial falloff and dialogue queue |
| film, moment | Timed in-engine shots, actors, fades, letterbox and skip; a closer camera while people talk, which any key ends. In both a soft light beside the camera (`Weather.soft`) keeps faces clear |
| display, menu, hud | Reusable native UI entities, navigation, localization, map and F3 overlays |
| profile | Options, binding swaps, quality presets and per-section persistence |

A mission beat in [story.lua](scripts/story.lua) supplies two localized strings for the title and action, a path of X/Z pairs and optional voice IDs or escort number. Add the corresponding patrol and chapter records as needed. [mission.lua](scripts/mission.lua) advances on an explicit interaction after proximity, escort and threat checks. Update household assignments in [cast.lua](scripts/cast.lua) when changing the order.

Guards sample perception at staggered intervals and use last-known positions. A small fixed cast is reused. Buildings, trees, sandbags, carts, boats and the player use physics shapes. NPCs use authored lanes and local ray checks. This is a village-specific navigation graph. It can miss obstacles off the path. Shots use projected character bounds, aim assistance and occlusion checks. There are no simulated real-world ballistics.

## Asset pipeline

Run these commands from the repository root with Python 3, NumPy, Pillow with complex text layout, FFmpeg and the included fonts. Install Python dependencies in a virtual environment. The generators import [Kadamati's mesh utilities](../kadamati/source/kit.py). Keep the original Noto files, landing illustration, birdsong and Sound outputs in place.

```sh
cd samples/1971/source
python3 fetch.py        # free scans, about 40 files, checked against sources.json
python3 leaves.py       # twigs, fronds and grass from single scanned leaves
python3 patterns.py     # bamboo, signs, board, tracks, net
python3 interface.py    # map, keys, ornament
python3 surfaces.py     # materials
python3 scans.py        # lantern, baskets, ferns: fewer triangles, smaller pictures
python3 plants.py       # trees, palms, bamboo, crops, grass; about five minutes
python3 views.py        # pictures of whole trees for the far level
python3 houses.py
python3 things.py
python3 land.py         # heights, mask, meshes for the picture and for physics
python3 audio.py
python3 build.py        # the scene and assets.json; always last
python3 check.py
```

Every step may run alone; `houses.py mosque` or `things.py jetty` makes only that. [layout.py](source/layout.py) holds the plan of the village, and all other steps read it. Intermediate files go to `build/1971-cache`. With the package `meshoptimizer` installed the models are written compressed (`EXT_meshopt_compression`); without it they are larger and look the same.

The people have their own steps. They take about 25 minutes and download about 400 MB of free sources to `build/people-source`:

```sh
python3 samples/1971/source/people_fetch.py
python3 samples/1971/source/people.py             # everybody, or only: people.py rafiq amina
```

[people.py](source/people.py) holds the table of the persons (age, build, face, skin, clothes). A person is shaped by [people_human.py](source/people_human.py), dressed by [people_wear.py](source/people_wear.py) with a small cloth simulation, painted into one picture for the clothes, one for the head and one for the rest of the skin, and written as a compressed .glb without clips. All clips are in three shared files: with a rifle, without one, and in a sari; [people_moves.py](source/people_moves.py) makes them. [people_scene.py](source/people_scene.py) gives each person its components: steps from the real speed, feet on uneven ground, aiming, eyes, face, breath and swinging cloth.

Of the other steps only the first needs network access. Skip it to reuse the checked-in pictures. For a birdsong replacement from the identical local source, copy `samples/kadamati/sounds/birds.ogg`. To rebake licensed local Sound masters pass three WAV paths to `audio.py` in the order theme, Rafiq, Amina. Each voice master has six eight-second slots. Without arguments the script regenerates only synthesized effects.

The scene builder uses fixed seeds and rewrites [the scene](scenes/shalukdia.json) and the manifest. Edit the generators to preserve changes.

Rifle and carbine are models of their own at the joint `weapon` of the person; both have a moving bolt.

After a change to motions, `body.lua` or the ways of people, `python3 samples/1971/source/people_postures.py build/release/bin/maze_player ferry` plays the recorded run and lists every posture that no body has (the same for `retry` and `letter`).

## The ground

[land.py](source/land.py) makes one picture of heights, about 14 cm for each pixel. The mesh, the mask of the material, the mesh for physics and the places of plants and houses all read it, so they fit together. The mask blends mud, wet clay, grass and leaves by height, so edges are ragged and never a straight line.

The first version was flat. Its recorded games, its paths for people and its sight checks had to go on working, so the ground stays close to flat where people walk: on 95 percent of the cart roads and yards within 5 centimetres, on the footpaths within 7. It goes further down only at ditches, banks, fields and water. Jolt carries the player over the real mesh. People who are moved by scripts read the same height with `N.ground`, and inverse kinematics puts their feet on it. Invisible boxes of the layer `ground` carry people on floors, steps, the jetty and the bridge. The guided walk (F and W) goes around what stands in its way, never turns into deep water, and frees itself from dead ends. W alone is never steered.

## Plants and distance

Trees grow by space colonisation and have three levels of detail; the last is a few cards with pictures of the tree itself. Ground cover is one model for each patch of land with thousands of instances (`EXT_mesh_gpu_instancing`). Shade in rooms and below eaves is baked into the vertex colours.

People have three models with the same skeleton and materials: the full one with 42,000 to 61,000 triangles, from 8 metres one with 7,000 to 8,800, and from 22 metres one with 2,100 to 2,400. The engine makes simpler levels of each by itself. [people_far.py](source/people_far.py) makes the two for the distance from the finished person: it leaves out what a layer of cloth hides, joins edges where that changes the shape least, and makes fewer but wider cards of hair. `people.py` runs it for each person. The same file sinks the skin below close cloth, up to a centimetre far from the hem, and lets it move with the cloth, so that it stays covered in every pose. In films, whose long lenses show faces large from afar, [body.lua](scripts/body.lua) moves the borders to 26 and 48 metres.

## Camera

The camera stands behind the right or left shoulder and follows with a little delay. A sphere cast keeps it out of walls. Under a roof it comes closer (`c.near`), and the eye of the picture opens for the darker room. A second ray goes from the player's chest to the camera: when something low hides him, such as a boat, a cart or sandbags, the camera comes in front of it within about half a second (`c.free`). While aiming it stays where it is.

## Title page

The painting (`D:painting` in [display.lua](scripts/display.lua)) covers the main menu, its pages and the end page. Meanwhile the camera is not active, so the engine draws no 3D world, only 2D. One exception: during the first eight pictures after the start the camera is active and looks at the river of the first film (`Film.ready`). Nobody sees it, but the graphics card then has models, pictures and shaders before the film begins.

## Performance boundaries

The presets in [profile.lua](scripts/profile.lua) set everything they need: picture scale with temporal upscaling, shadows, fog in the air, reflections, occlusion, contact shadows, depth of field, motion blur, size of pictures and how far plants are drawn (`detail_distance`). Rain, drops and fireflies exist only near the camera. On Low, Medium and High the shadows of everything that stands still are kept and drawn again only when the camera has moved one or two metres (`still_shadows`). The price: shadows of leaves do not sway there; on Ultra and Cinematic they do. [project.json](project.json) starts with the picture size of Medium (`texture_detail` 0.5), so the default loads every picture only once; from High on they are loaded again in full size. Colours of the sky are set rarely, because each change recalculates its light. No adaptive resolution, fluid simulation or motion capture made for this sample is claimed. See the [benchmark](BENCHMARK.md).
