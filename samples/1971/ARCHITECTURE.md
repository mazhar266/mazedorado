# Native architecture

## Runtime

Mazedorado owns the render loop, native input, graphics backend, Jolt physics, text shaping, audio mixer, animation sampling and save I/O. There is no browser build. [project.json](project.json) names the actions, axes and initial scene. [assets.json](assets.json) maps stable identifiers to the files.

| Module in scripts | Responsibility |
|---|---|
| stage | Scene references, pause-aware updates and post-physics camera |
| mission, story | Checkpoints, events, objective paths, patrol layouts and bilingual dialogue |
| navigation, cast | Road waypoints, local steering, animation decisions, threat awareness, companion and evacuation |
| controller | Jolt capsule velocity, stances, stamina, pose blending, collision-aware shoulder camera and combat |
| weather, sound | Rain volume, wind motion, light, pooled flashes, sound layers, spatial falloff and dialogue queue |
| film | Timed in-engine shots, actors, fades, letterbox and skip |
| display, menu, hud | Reusable native UI entities, navigation, localization, map and F3 overlays |
| profile | Options, binding swaps, quality presets and per-section persistence |

A mission beat in [story.lua](scripts/story.lua) supplies two localized strings for the title and action, a path of X/Z pairs and optional voice IDs or escort number. Add the corresponding patrol and chapter records as needed. [mission.lua](scripts/mission.lua) advances on an explicit interaction after proximity, escort and threat checks. Update household assignments in [cast.lua](scripts/cast.lua) when changing the order.

Guards sample perception at staggered intervals and use last-known positions. A small fixed cast is reused. Buildings, trees, sandbags and the player use physics shapes. NPCs use authored lanes and local ray checks. This is a village-specific navigation graph. It can miss obstacles off the path. Shots use projected character bounds, aim assistance and occlusion checks. There are no simulated real-world ballistics.

## Asset pipeline

Run these commands from the repository root with Python 3, NumPy, Pillow with complex text layout, FFmpeg and the included fonts. Install Python dependencies in a virtual environment. The generators import [Kadamati's mesh utilities](../kadamati/source/kit.py). Keep the original Noto files, landing illustration, birdsong and Sound outputs in place.

```sh
python3 samples/1971/source/fetch.py
python3 samples/1971/source/patterns.py
python3 samples/1971/source/village.py
python3 samples/1971/source/characters.py
python3 samples/1971/source/audio.py
python3 samples/1971/source/build.py
python3 samples/1971/source/check.py
```

Only the first step needs network access. Skip it to reuse checked-in CC0 maps offline. It verifies existing files or obtains missing ones using Poly Haven's provider API. For a birdsong replacement from the identical local source, copy `samples/kadamati/sounds/birds.ogg`. ImageGen supplied the finished title illustration. To rebake licensed local Sound masters pass three WAV paths to `audio.py` in the order theme, Rafiq, Amina. Each voice master has six eight-second slots. Without arguments the script regenerates only synthesized effects.

The scene builder uses seed 197108. It rewrites materials, terrain, roads, water, [the scene](scenes/shalukdia.json) and manifest. Edit the generators to preserve changes. The movement plane is flat with explicit collision steps. Terrain depressions and scripted swim regions approximate depth. The cast builder generates a shared joint hierarchy with rigid vertex weights and twenty clips per model. The short and long weapon variants share material slots. Clothing and body proportions are selected at generation time.

## Performance boundaries

The sample uses draw distances for plants, engine culling, repeated shared models, HDR sky lighting, directional cascades, material normals, filmic tone mapping, fog and preset-dependent ambient occlusion and bloom. Water reflects the environment approximately. Rain is a camera-local particle emitter. The sky is a fixed HDR panorama. The controls select a fixed render scale per preset. No adaptive resolution, fluid simulation, volumetric cloud solver, bespoke mesh streaming, cinematic depth of field, motion blur, motion capture or foot IK is claimed. See the [benchmark](BENCHMARK.md).
