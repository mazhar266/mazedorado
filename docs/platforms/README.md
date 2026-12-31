# Consoles and phones

Plans for five more platforms. Nothing of this is built yet. Checked against public sources on 31 December 2026; rules and prices of the platform owners change, so check them again before each step.

| Platform | Plan | Can we start now? | Closest to what we have |
|---|---|---|---|
| Android | [android.md](android.md) | Yes | Vulkan as on Linux, ARM64 as on the Mac |
| iPhone and iPad | [ios.md](ios.md) | Yes, with a Mac | ARM64 and Apple's graphics, but not through MoltenVK |
| Xbox Series X and S | [xbox.md](xbox.md) | The part for Windows yes; the console after approval | Direct3D 12 as on Windows |
| PlayStation 5 | [ps5.md](ps5.md) | Only after approval by Sony | x86-64, but a graphics interface of its own |
| Nintendo Switch 2 | [switch-2.md](switch-2.md) | No: Nintendo takes no requests at the moment | ARM64, little memory |

## Order

1. **Groundwork**, see below. Every platform needs it, and the desktop gains from it too.
2. **Android.** No approval, cheap devices, and the first real test of touch, files in a package and weak graphics chips.
3. **iOS.** Uses the same touch and package work. Its graphics part also replaces MoltenVK on the Mac.
4. **Xbox.** The application costs nothing, so it can run beside the work on phones.
5. **PlayStation 5.** The largest graphics job.
6. **Switch 2**, as soon as Nintendo opens the access.

One platform at a time gets finished. Two half-done ports help nobody.

## Two rules for consoles

**Secret things stay out of this repository.** The development kits of Sony, Nintendo and Microsoft's console part are under a non-disclosure agreement. Their code, headers, documents, error messages and measured numbers may not appear here, in the wiki, in public CI or in a public issue. These plans use public sources only and must stay like that.

So the console part lives in private repositories, one for each platform, which only approved people can open. This repository offers the places where it plugs in, and nothing that hints at what is behind them. The MIT licence of the engine allows closed parts.

**Approval is for a company or person and a game, not for an engine.** Somebody who makes a game with Mazedorado for a console needs their own approval first. Only then may we share the private part with them.

## Groundwork

Size: S is a small change, M touches one or two modules, L touches several and needs new tools, XL is a project of its own.

| # | Step | Size | Done when |
|---|---|---|---|
| G1 | **Files through one door** | M | A game runs from a single read-only file on Linux, Windows and macOS, with all replays unchanged |
| G2 | **Going to the background and coming back** | M | A test sends the game away and back at any frame: sound stops, nothing is lost, the picture returns |
| G3 | **Gamepad only, with the right names** | S | Every sample can be played from start to end without keyboard and mouse, and shows the buttons of the pad in use |
| G4 | **Content prepared before it ships** | L | A packed game compresses nothing on the device of the player |
| G5 | **Budgets** | M | Tests fail when a sample needs more memory or time than its budget |
| G6 | **Building for another system** | M | CI builds the player for ARM64 Linux on an x86-64 computer |
| G7 | **A memory limit for Lua** | M | A script that uses too much gets an error, and the game goes on |

What the code does today, and what has to change:

- **G1.** `engine/platform/src/files.cpp` and the picture cache in `engine/render3d/src/textures.cpp` open files with the C++ standard library, and look at real paths and times of change. In a phone package or on a console there is no ordinary folder. All reading has to go through `maze::read_bytes`, with a source behind it: a folder, one packed file, or the package of the system. Saved games stay in `SaveStore`, which gets a replaceable place to store them. SDL3 has an interface for both (`SDL_storage.h`).
- **G2.** The player knows only a window that loses the focus. Phones and consoles stop a program, take the screen away, and may end it without asking. SDL reports this with events that must be answered at once, before the normal event loop. A lost graphics device has no way back today; at least the swap chain must be made again.
- **G3.** Bindings such as `pad:south` name the place of a button, which is right. Texts such as "press A" need its label, which differs between the makers. SDL knows it (`SDL_GetGamepadButtonLabel`); Lua needs a function for it. Also needed: which device was used last, and what happens when the pad is switched off.
- **G4.** Pictures are compressed on the computer of the player, to BC7 and BC5. Consoles can use these formats, most phones need ASTC. A tool packs a game for one platform: pictures compressed, scenes checked, everything in one file. This is also what the [roadmap](../plan.md#after-30) calls "export from the editor".
- **G5.** *1971* on Medium holds about 363 MB itself and 375 MB for the graphics card, see its [benchmark](../../samples/1971/BENCHMARK.md#memory). A new quality `mobile` below `low` is likely.
- **G6.** The shader compiler already runs on the building computer and not on the target. The other CMake files still ask only for Windows, Apple and "the rest", and treat Android like a Linux desktop. The player must become a library with a small start file for each system, because phones and consoles have no command line.
- **G7.** Already on the roadmap. On a desktop a greedy script is a nuisance, on a console it ends the game.

**Rules that stay:** a replay gives the same game on every platform; projects of version 2 run unchanged; new fields never appear in version 1 files; no platform names in Lua scripts, only abilities such as "has touch".

## Which game goes first

*Warm by Nightfall* is the test game for 3D: its code has the MIT licence, its pictures and sounds are CC0, it is small (14 MB) and works with a gamepad. *Coin Runner* is the one for 2D.

*1971* and *Skyhop* have the GPL 3, and so do the pictures, maps and one sound of the tank game. Shops and consoles restrict what users may do with a program, which does not go together with the GPL. Whoever owns all rights of a game can also publish it under other terms; for files of other people that is not possible. This is a warning and not legal advice.

## Our libraries

| Library | Android | iOS | Xbox | PlayStation 5 | Switch 2 |
|---|---|---|---|---|---|
| SDL3 | public | public | public code, needs the closed kit | closed port, free for approved developers | closed port, free for approved developers |
| NRI (graphics) | Vulkan | Metal 4, iOS 26 or newer | possible, nothing public | possible, nothing public | possible, nothing public |
| Slang (shaders) | SPIR-V | Metal | DXIL | no public way | no public way |
| Jolt (3D physics) | yes | yes | not named, close to Windows | a file from the developer forum of a console it calls "Platform Blue" | not named |
| Box2D, Lua, HarfBuzz and the other small ones | plain C and C++ | plain C and C++ | plain C and C++ | plain C and C++, untested | plain C and C++, untested |

Lua runs as an interpreter that makes no machine code at run time. That matters: phones and consoles forbid programs to do that.

Sources: [SDL platforms](https://wiki.libsdl.org/SDL3/README-platforms), [NRI](https://github.com/NVIDIA-RTX/NRI), [Jolt](https://github.com/jrouwe/JoltPhysics).
