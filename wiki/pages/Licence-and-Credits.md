## The engine

Mazedorado has the [MIT licence](repo:LICENSE). In short, and without replacing the text of the licence:

- You may use it, change it and share it, also for money.
- You may make closed games with it and sell them. You do not have to show the source of your game or of your changes to the engine.
- Your game has to come with the file `LICENSE` and the folder `licenses` of the package.
- There is no warranty.

Version 1 and the release 2.0.0 were published under the GNU General Public License, version 3, which asks for more.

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

The scripts have the MIT licence too, with two exceptions: [1971](repo:samples/1971/LICENSE) and [Skyhop](repo:samples/skyhop/LICENSE) have the GNU General Public License, version 3. The pictures, the helicopter sound and the maps of the [tank game](repo:samples/tank/CREDITS.md) have it too; do not use them in a closed game.

Each game lists where its pictures, models, sounds and fonts come from:

| Game | Sources |
|---|---|
| 1971 | [Credits](repo:samples/1971/CREDITS.md), [asset register](repo:samples/1971/ASSET_LICENSES.md) |
| Warm by Nightfall | [Credits](repo:samples/warm-by-nightfall/CREDITS.md) |
| Kadamati Rally | [Credits](repo:samples/kadamati/CREDITS.md) |
| Skyhop | [Credits](repo:samples/skyhop/CREDITS.md) |
| Fossil Street | [Credits](repo:samples/beat-them-up/CREDITS.md) |
| Tank | [Credits](repo:samples/tank/CREDITS.md) |
| Arena, Coin Runner, The Sun Stone | [Origin of the files](Sample-Details#origin-of-the-files) |

## People

- Mazhar Ahmed, author
- Version 1 started from the course [2D game engine](https://courses.pikuma.com/courses/2dgameengine) by Pikuma
