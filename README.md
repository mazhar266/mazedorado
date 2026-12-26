# Mazedorado 2

A general purpose 2D game engine in C++20 with Lua, for Linux, Windows and macOS.

A game is a folder with data files and Lua scripts. The engine knows nothing about the rules of a game, so a shooter, a platformer and an RPG run on the same program, without changing any C++ code.

- Sprites, animations, cameras, text and [Tiled](https://www.mapeditor.org) maps
- Rigid body physics with Box2D
- Sounds and music
- Keyboard, mouse and gamepad through named actions
- Lua scripts and assets that reload while the game runs
- Scenes and prefabs in JSON files
- An editor

This is version 2. [Version 1](https://github.com/mazhar266/mazedorado/tree/v1) is on the `v1` branch.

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

To see how fast a game is on your computer, write the time of every part of a frame to a file: `maze_player <folder> --hidden --window 1920x1080 --benchmark result.json`.

## Test

```bash
ctest --preset release
```

This runs one test program per module, starts every sample in the player and the editor without a display, and plays recorded input through whole levels. Add `-j4` to run four tests at the same time. To run only one group: `-R physics2d` (a module), `-L smoke` or `-L replay`.

The recordings are in `samples/<game>/tests`. [tests/smoke/replays.json](tests/smoke/replays.json) says how many frames each one runs and which text the game must have logged at the end.

Before a commit, format the code with clang-format 18, which CI checks:

```bash
cmake -DMODE=fix -P cmake/Format.cmake
```

New `.cpp` files in `engine/<module>/src`, `editor/src` and `tests/<module>` are found automatically; no CMake file has to be changed.

Shaders are written in [Slang](https://shader-slang.org). CMake downloads its compiler and runs it during the build, so changed `.slang` files are compiled like C++ files.

## Packages

`cpack --config build/release/CPackConfig.cmake` makes an archive with the player, the editor, the samples and the documentation. Pushing a tag such as `v2.0.0` builds the archives for all three systems and attaches them to a GitHub release. The tag must match the version in `CMakeLists.txt`.

The programs are not signed. On macOS, run `xattr -dr com.apple.quarantine <folder>` once after unpacking a downloaded archive. The Linux archive needs Ubuntu 24.04 or a system of the same age or newer.

## Documentation

- [Tutorial](docs/tutorial.md): make a small game, step by step
- [Engine guide](docs/guide.md): the ideas behind the engine
- [Editor](docs/editor.md)
- [Architecture and file formats](docs/architecture.md)
- [Components](docs/components.md)
- [Lua API](docs/lua-api.md)
- [Roadmap](docs/plan.md)

## Credits

- Mazhar Ahmed
- Version 1 started from the course [2D game engine](https://courses.pikuma.com/courses/2dgameengine) by Pikuma

The licence is in [LICENSE](LICENSE). Licences of the libraries are in the folder `licenses` of every package.
