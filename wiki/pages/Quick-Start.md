From nothing to a running game in a few minutes. There are two ways: a package with finished programs, or your own build.

## With a package

1. Get a package for your system. Packages of finished versions are on the page [Releases](https://github.com/mazhar266/mazedorado/releases). Test packages of newer states are at the bottom of a [run on the page Actions](https://github.com/mazhar266/mazedorado/actions) whose title contains `[package]`; you must be signed in to GitHub to download those.
2. Unpack it into a folder of its own. A test package from the page Actions has a second archive inside: unpack that one too.
3. Read `START-HERE.txt`, and start a game:

| System | 3D adventure | 1971 | Editor |
|---|---|---|---|
| Linux | `./play-warm-by-nightfall.sh` | `./play-1971.sh` | `./editor.sh` |
| Windows | `play-warm-by-nightfall.bat` | `play-1971.bat` | `editor.bat` |
| macOS | `play-warm-by-nightfall.command` | `play-1971.command` | `editor.command` |

The programs are not signed. On macOS, run `xattr -dr com.apple.quarantine <folder>` once after unpacking. Windows may say that it protected your PC: choose **More info** and **Run anyway**.

[Install](Install) lists what each system needs.

## With your own build

```bash
git clone https://github.com/mazhar266/mazedorado.git
cd mazedorado
cmake --preset release
cmake --build --preset release
./build/release/bin/maze_player samples/warm-by-nightfall
```

On Linux, install the system packages first; on Windows, use the x64 Native Tools Command Prompt. Both are described in [Build from source](Build-from-Source).

## Play the other games

Every folder in `samples/` is a game. Give its path to the player:

```bash
./maze_player samples/platformer
```

[Sample games](Sample-Games) shows all nine.

## Make your own

1. Start the editor and choose **New project**.
2. Press F5 to play what is there. Press it again to stop.
3. Go on with the [2D tutorial](Tutorial-2D) or the [3D tutorial](Tutorial-3D).
