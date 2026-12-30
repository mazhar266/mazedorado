For people who want to change the engine, not only make games with it. The rules in short are in [CLAUDE.md](repo:CLAUDE.md); the design is in [Architecture](Architecture).

## Set up

[Build from source](Build-from-Source) lists what each system needs. Use the preset `debug` while you work:

```bash
cmake --preset debug
cmake --build --preset debug
ctest --preset debug -LE "smoke|replay" -j4
```

The last line runs the tests of the modules. Everything, with the recorded games, takes several minutes: `ctest --preset debug -j3`.

## Where things are

| Folder | Contents |
|---|---|
| `engine/<module>` | One library per folder, with public headers in `include`. The [module table](Architecture#modules) says which module may use which |
| `editor` | The editor |
| `samples` | The nine games. They are also the large tests |
| `tests/<module>` | Tests of a module |
| `docs` | The documentation. The reference pages of this wiki are made from it |
| `wiki` | The pages that exist only in this wiki, and the script that makes it |
| `cmake`, `packaging` | Libraries, shaders, packages |

New `.cpp` files in `engine/<module>/src`, `editor/src` and `tests/<module>` are found by themselves.

## Rules that must not be broken

1. **No game rules in the engine.** Health, damage and enemies belong in Lua. If a sample needs a change in C++ that only it would use, the design is wrong.
2. **Projects of version 2 run unchanged.** Their tests, pictures and recordings are never changed to get something through.
3. **Files of version 1 stay valid** and are saved as version 1 while they use nothing new. New fields are marked as belonging to version 2.
4. **The same input gives the same game** on all systems.
5. **Messages of the graphics validation are errors.** Correct the cause; do not hide the message.
6. **Free licences only.** Libraries have a fixed version with a checksum. Pictures, models and sounds are original or CC0, with their source in the `CREDITS.md` of the game.
7. **The documentation changes together with the code.**

## Before you commit

```bash
cmake -DMODE=fix -P cmake/Format.cmake    # clang-format 18
ctest --preset debug -j3
python3 wiki/build.py --check             # links and headings of the documentation
```

GitHub then builds and tests every push on Linux (GCC, Clang, and without 3D), Windows and macOS. `[package]` in the message of a commit also makes test packages for the three systems.

## When a recorded game fails

A change to physics, to the order of a frame or to a script can shift a recording. Find out why before you record a new one: for the 2D games, a shifted recording is always a mistake in the change. The [table of recordings](Sample-Details#tests) says what each one does.

## Write shaders for every driver

Shaders are written in [Slang](https://shader-slang.org) and run on Vulkan, Direct3D 12 and Metal, which do not forgive the same things. The rules that came out of real failures are in [3D modules](3D-Modules#gpu).
