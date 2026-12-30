Most problems say what they are: in the terminal, in a box on the screen, and in the log file. Look there first.

## Where the log is

`log.txt` is in a folder of its own for each game. For the game with the `id` `warm-by-nightfall` that is:

| System | File |
|---|---|
| Linux | `~/.local/share/mazedorado/warm-by-nightfall/log.txt` |
| Windows | `%APPDATA%\mazedorado\warm-by-nightfall\log.txt` |
| macOS | `~/Library/Application Support/mazedorado/warm-by-nightfall/log.txt` |

The first line names the version of the engine and the system. The log of the editor opens with **Help > Open the log folder**.

## A game does not start

| System | You see | Do this |
|---|---|---|
| All | A 3D game says `no graphics device for 3D found` | Update the driver of the graphics card and restart the computer |
| All | You are not sure if it is the game or the card | Run `maze_gpu_demo`. If it does not start either, it is the driver |
| Linux | 3D does not start, or is very slow | `vulkaninfo --summary` (package `vulkan-tools`) must show your card. NVIDIA cards need the driver from NVIDIA, not "nouveau" |
| Linux | `GLIBC not found` | The Linux is too old for the package: [build it yourself](Build-from-Source) |
| Linux | No window, or a broken one, on Wayland | `SDL_VIDEODRIVER=x11 ./maze_player samples/skyhop` |
| Windows | "Windows protected your PC" | **More info**, then **Run anyway**. The programs are not signed |
| Windows | 3D does not start, or the picture is broken | Use Vulkan: `set MAZE_GPU_BACKEND=vulkan`, then start the game in the same window |
| macOS | "Apple could not verify" or "is damaged" | `xattr -dr com.apple.quarantine <folder>` |
| macOS | "Bad CPU type in executable" | The package needs Apple silicon; it does not run on a Mac with an Intel processor |
| macOS | 3D does not start | `libMoltenVK.dylib` must be beside the programs |

## The wrong graphics card is used

On a computer with two cards, name the one you want. On Linux and macOS:

```bash
MAZE_GPU_ADAPTER=NVIDIA ./maze_player samples/kadamati
```

On Windows, in the command window:

```bat
set MAZE_GPU_ADAPTER=NVIDIA
maze_player samples\kadamati
```

## The game is slow

1. Choose a lower quality in the settings of the game.
2. Close other programs, and plug in a laptop.
3. Check that the right graphics card is used, see above.
4. Measure it: [benchmark](Player-Options#benchmark). The file says how long each part of a picture takes.

## Building does not work

| You see | Do this |
|---|---|
| CMake says that the Windows 3D build needs a 64 bit compiler | Open the **x64 Native Tools Command Prompt for VS 2022** and run `cmake --fresh --preset release` |
| CMake does not find `dxcompiler.dll` | Install the Windows SDK in the Visual Studio Installer, or set `MAZE_DXC_DIRECTORY` to the folder of that file |
| Missing headers of X11, Wayland or ALSA on Linux | Install the [packages for Linux](Build-from-Source#linux) |
| A download fails | The first configuration needs the internet. Run it again; what is finished is kept |
| You need only 2D | `cmake --preset release-2d` builds without the 3D parts and downloads less |

## My own game does not do what it should

- [When something goes wrong in 2D](Tutorial-2D#when-something-goes-wrong)
- [When something goes wrong in 3D](Tutorial-3D#when-something-goes-wrong)
- [Finding errors](Engine-Guide#finding-errors)
- [Problems in the editor](Editor#if-something-goes-wrong)

## Reporting a problem

Open an [issue](https://github.com/mazhar266/mazedorado/issues) with:

1. what you did and what happened,
2. the file `log.txt`,
3. your system, graphics card and driver version. **Help > About Mazedorado > Copy** in the editor collects these.

For wrong colours or flickering in 3D, set the environment variable `MAZE_GPU_VALIDATION` to `1`, start the game again, and send the new log. On Linux this needs the package `vulkan-validationlayers`, on Windows the feature "Graphics Tools".
