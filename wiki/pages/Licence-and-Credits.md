## The engine

Mazedorado has the [GNU General Public License, version 3](repo:LICENSE). In short, and without replacing the text of the licence:

- You may use, study, change and share it.
- Who gives a program that contains the engine to others must offer them its source code under the same licence. A published game contains `maze_player`, so this concerns the player that you ship with it.

Read the licence before you publish or sell something.

## Libraries

They are linked into the programs, and every package has their licence texts in the folder `licenses`.

| For | Library |
|---|---|
| Window, input, sound, pictures, text | SDL3 with SDL3_image, SDL3_mixer and SDL3_ttf, FreeType, HarfBuzz, SheenBidi, libunibreak |
| Physics | Box2D (2D), Jolt (3D) |
| Scripts and data | Lua, sol2, nlohmann/json |
| 3D graphics | NRI, Slang, Vulkan Memory Allocator, D3D12 Memory Allocator, MoltenVK (macOS) |
| Models and pictures | cgltf, meshoptimizer, stb, bc7enc |
| Editor and tests | Dear ImGui, doctest |

## Sample games

Pictures, models and sounds are original or free to use. Each game lists its sources:

| Game | Sources |
|---|---|
| 1971 | [Credits](repo:samples/1971/CREDITS.md), [asset register](repo:samples/1971/ASSET_LICENSES.md) |
| Warm by Nightfall | [Credits](repo:samples/warm-by-nightfall/CREDITS.md) |
| Kadamati Rally | [Credits](repo:samples/kadamati/CREDITS.md) |
| Skyhop | [Credits](repo:samples/skyhop/CREDITS.md) |
| Fossil Street | [Credits](repo:samples/beat-them-up/CREDITS.md) |
| Tank, Arena, Coin Runner, The Sun Stone | [Origin of the files](Sample-Details#origin-of-the-files) |

## People

- Mazhar Ahmed, author
- Version 1 started from the course [2D game engine](https://courses.pikuma.com/courses/2dgameengine) by Pikuma
