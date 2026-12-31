# Mazedorado 3

A general purpose 2D and 3D game engine in C++20 with Lua, for Linux, Windows and macOS.

A game is a folder with data files and Lua scripts. The engine knows nothing about the rules of a game, so a shooter, a platformer, an RPG and a 3D adventure run on the same program, without changing any C++ code.

![1971, a 3D sample game: Rafiq meets the teacher Amina in front of the village school. The text is in Bangla](docs/images/1971.jpg)

[*1971: The Last Ferry*](samples/1971/README.md) is one of four 3D [samples](samples/README.md) made with data and Lua. In a Bengali village in August 1971, during the monsoon, the Mukti Bahini fighter Rafiq helps the teacher Amina reunite three families and bring them to the last boat. The game speaks Bangla, with menus and subtitles also in English.

The others: race against the clock over 2.4 kilometres in *Kadamati Rally*, jump between floating gardens in *Skyhop*, or carry the fire through a snowed-in mountain village in *Warm by Nightfall*.

**For 2D and 3D games**

- Lua scripts and assets that reload while the game runs
- Scenes and prefabs in JSON files, with parents and children
- Keyboard, mouse and gamepad through named actions
- Sounds and music, also with a place in the world
- An editor for both

**2D**

- Sprites, animations, cameras, text and [Tiled](https://www.mapeditor.org) maps
- Rigid body physics with Box2D

**3D**

- Models, materials and animations from glTF files
- Physics and a character controller with Jolt
- Sun, point and spot lights with shadows, sky and fog, HDR, bloom, ambient occlusion, temporal anti-aliasing
- Reflections, light that bounces, light in fog, depth of field and motion blur, with settings for slow and fast computers
- Weather, wet surfaces, water, and plants and cloth in the wind
- Blended skeletal animations; feet, hands, heads and eyes that reach or follow their place; faces, swinging hair and cloth
- Particles
- Levels of detail, instancing, and culling on the processor or on the graphics card
- Vulkan on Linux, Direct3D 12 or Vulkan on Windows, Metal through MoltenVK on macOS
- 2D sprites, shapes and text on top, for menus and scores

![The editor with a small 3D level](docs/images/editor-3d.png)

**Projects of version 2 run unchanged** in version 3 and stay 2D. [Version 1](https://github.com/mazhar266/mazedorado/tree/v1) is separate code on the `v1` branch.

3.0 is new. The 3D part passes its tests on all three systems, but those run on computers without a graphics card. On a real one, an NVIDIA RTX 3060 Laptop with Direct3D 12, *Warm by Nightfall* runs at 435 pictures per second in 1920 × 1080 and *1971* at 140 to 171; see [the benchmark](samples/1971/BENCHMARK.md) of *1971*. The [roadmap](docs/plan.md#status-1) says what is proven and what is not.

## Start with a package

A package contains the player, the editor, nine sample games and the documentation. Unpack it and read `START-HERE.txt`. Packages of finished versions are on the page [Releases](https://github.com/mazhar266/mazedorado/releases).

| System | Needs |
|---|---|
| Linux, x86-64 | Ubuntu 24.04 or a system of the same age or newer; for 3D a driver with Vulkan 1.2 |
| Windows, x86-64 | Windows 10 or 11; for 3D a current driver of the graphics card |
| macOS | 13.3 or newer on **Apple silicon** (M1 or newer). The package does not run on Macs with an Intel processor |

The programs are not signed. On macOS, run `xattr -dr com.apple.quarantine <folder>` once after unpacking a downloaded archive; Windows may ask before the first start.

## Build

You need CMake 3.24 or newer, Ninja, Git and a C++20 compiler: GCC 13, Clang 17, Visual Studio 2022 or Xcode 15, or a newer version of these. CMake downloads all libraries during the first configuration (about 85 MB, and up to 130 MB more for 3D) and links them statically, so there is nothing else to install, except on Linux.

### Linux

SDL needs the development files of the display and sound systems. On Ubuntu 24.04 or newer:

```bash
sudo apt install build-essential cmake ninja-build pkg-config \
  libx11-dev libxext-dev libxrandr-dev libxcursor-dev libxfixes-dev libxi-dev libxss-dev libxtst-dev \
  libwayland-dev wayland-protocols libdecor-0-dev libxkbcommon-dev libdrm-dev libgbm-dev \
  libgl1-mesa-dev libgles2-mesa-dev libegl1-mesa-dev \
  libasound2-dev libpulse-dev libpipewire-0.3-dev libdbus-1-dev libudev-dev
```

3D projects need a driver with Vulkan 1.2 when they run, which current drivers of AMD, Intel and NVIDIA have. Without a graphics card, `mesa-vulkan-drivers` has a slow one that works on the processor. For the tests of the 3D modules, also install `vulkan-validationlayers` and `xvfb`.

### macOS

```bash
xcode-select --install
brew install cmake ninja
```

macOS 13.3 or newer is needed to run the programs. For 3D, CMake downloads MoltenVK, which translates Vulkan to Apple's Metal. The library `libMoltenVK.dylib` must stay next to the programs when you copy them; packages contain it.

### Windows

Install Visual Studio 2022 with "Desktop development with C++", which includes CMake and Ninja. Run the commands below in the **x64 Native Tools Command Prompt**.

The shaders for Direct3D 12 are compiled with `dxcompiler.dll` from the Windows 10 or 11 SDK, which is part of that installation. If CMake does not find it, install the SDK in the Visual Studio Installer, or set `MAZE_DXC_DIRECTORY` to the folder of that file.

### All systems

```bash
cmake --preset release
cmake --build --preset release
```

The programs are then in `build/release/bin`. Use the preset `debug` for a build with debug information and checks.

| Option | Default | Meaning |
|---|---|---|
| `MAZE_BUILD_EDITOR` | `ON` | Build the editor |
| `MAZE_BUILD_TESTS` | `ON` | Build the tests |
| `MAZE_ENABLE_3D` | `ON` | Build the 3D modules. With `OFF`, NRI, Slang and the other libraries for 3D are not downloaded, and only 2D projects run |
| `MAZE_WARNINGS_AS_ERRORS` | `OFF` | Stop at warnings in the engine's own code |

For example: `cmake --preset release -DMAZE_BUILD_EDITOR=OFF`.

## Run

Every folder in `samples/` is a game. Give its path to the player or the editor:

```bash
./build/release/bin/maze_player samples/<name>
./build/release/bin/maze_editor samples/<name>
```

On Windows, write `build\release\bin\maze_player samples\<name>`. All options of the player are in [docs/architecture.md](docs/architecture.md#maze_player).

Press Alt+Enter or F11 for full screen.

To see how fast *1971* is on your computer, close other programs and run this. It plays two places on Low, Medium and High in 1920 × 1080 and writes the results to `build/1971-benchmark/report.md`:

```bash
python3 samples/1971/source/benchmark.py
```

It needs a graphics card and Python 3.9 or newer; [the benchmark](samples/1971/BENCHMARK.md) has the details. For any other game, `--benchmark` writes the time of every part of a frame to a file:

```bash
./build/release/bin/maze_player samples/<name> --window 1920x1080 --frames 3600 --benchmark result.json
```

In a package, the launcher `benchmark` measures *Warm by Nightfall* in this way.

## Test

```bash
ctest --preset release
```

This runs one test program per module, starts every sample in the player and the editor without a display, and plays recorded input through whole levels. Add `-j4` to run four tests at the same time. To run only one group: `-R physics2d` (a module), `-L smoke` or `-L replay`.

`ctest --preset compat` proves that projects of version 2 work as before. Tests that draw in 3D have the label `gpu`; without a graphics card and without Mesa's software driver they are skipped.

The recordings are in `samples/<game>/tests`. The file `tests/smoke/replays.json` says how many frames each one runs and which text the game must have logged at the end.

Before a commit, format the code with clang-format 18, which CI checks:

```bash
cmake -DMODE=fix -P cmake/Format.cmake
```

New `.cpp` files in `engine/<module>/src`, `editor/src` and `tests/<module>` are found automatically; no CMake file has to be changed.

Shaders are written in [Slang](https://shader-slang.org). CMake downloads its compiler and runs it during the build, so changed `.slang` files are compiled like C++ files.

## Packages

`cpack --config build/release/CPackConfig.cmake` makes an archive with the programs, the samples, the documentation, launchers and `START-HERE.txt`; the last two come from the folder `packaging`. A package runs on systems that are at least as new as the one that built it.

On GitHub, a push with `[package]` in the commit message builds test packages for all three systems; they are at the bottom of the page of that run. Pushing a tag such as `v3.0.0` attaches them to a GitHub release. The tag must match the version in `CMakeLists.txt`.

## Documentation

- [Tutorial](docs/tutorial.md): make a small 2D game, step by step
- [3D tutorial](docs/tutorial-3d.md): make a small 3D game
- [Engine guide](docs/guide.md): the ideas behind the engine
- [Editor](docs/editor.md)
- [Architecture and file formats](docs/architecture.md)
- [Components](docs/components.md)
- [Lua API](docs/lua-api.md)
- [Roadmap](docs/plan.md)
- [Consoles and phones](docs/platforms/README.md): plans for Android, iOS, Xbox, PlayStation 5 and Switch 2

The [wiki](https://github.com/mazhar266/mazedorado/wiki) has the same pages in smaller parts, and an overview of all games. It is made from these files, see [wiki/README.md](wiki/README.md).

## Credits

- Mazhar Ahmed
- Version 1 started from the course [2D game engine](https://courses.pikuma.com/courses/2dgameengine) by Pikuma

## Licence

Mazedorado has the [MIT licence](LICENSE). You may use and change it, make games with it, keep the source of your game closed, and sell it. Give the file `LICENSE` and the folder `licenses`, with the licences of the libraries, along with your game.

Not everything in this repository has the MIT licence:

- The sample games [1971](samples/1971) and [Skyhop](samples/skyhop) have the GNU General Public License, version 3; the text is in their folders.
- The pictures, the helicopter sound and the maps of the sample [tank](samples/tank/CREDITS.md) come from the course named above and have the GPL 3 too. Do not use them in a closed game.
- Fonts, music, sounds and pictures of others keep their licences. They are named in the folder of each game and in [samples/README.md](samples/README.md#origin-of-the-files).

Version 1 and the release 2.0.0 were published under the GNU General Public License, version 3.
