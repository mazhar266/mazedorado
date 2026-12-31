# Android

**In short:** the first platform to do. Everything we need is public, and a phone is enough to begin. 2D comes first, because it draws through SDL and runs on far more devices than our 3D renderer. Read the [overview](README.md) before this plan.

## What Google asks for

| Subject | Rule |
|---|---|
| Account | 25 US dollars once, with proof of identity |
| New personal accounts | A closed test with at least 12 people for 14 days in a row before the first release |
| Target version | New apps and updates must target Android 16 (API 36) |
| 16 KB memory pages | Needed for programs with C++ code. From 1 February 2027, updates without it are refused. NDK r28 or newer does it by itself |
| Size | 500 MB for the base, 1.5 GB for one asset pack, 4 GB in total at installation. All nine samples together have about 120 MB |
| Outside of Google Play | From 2027 developers need a verified identity world-wide; it began in four countries in September 2026 |

## What we have

- SDL3 runs on Android 5 and newer; NRI has an Android window for Vulkan; Jolt lists Android.
- ARM64 is proven: every replay gives the same game on Apple's processors as on x86-64.
- Shaders are compiled to SPIR-V while the engine is built, so the phone needs no compiler.
- Effects can be switched off one by one, and the 3D picture can be drawn smaller than the screen.

## What is missing

- **Files:** what is inside of an Android package is not a file that the C++ library can open ([G1](README.md#groundwork)).
- **Touch:** the engine ignores fingers.
- **Leaving the game:** Android takes the window away when a call comes in ([G2](README.md#groundwork)).
- **Build:** `cmake/MazeGpu.cmake` looks for X11 and Wayland on everything that is neither Windows nor Apple.
- **Pictures:** ASTC instead of BC7 ([G4](README.md#groundwork)).
- **Weak spots of phone graphics:** phones draw in tiles and share their memory with the processor. Many passes over the full picture, as in our 3D renderer, are expensive there, and a hot phone slows down.

## Milestones

| # | Milestone | Size | Done when |
|---|---|---|---|
| A1 | **2D starts** | M | *Coin Runner* runs on a real phone with a gamepad, 60 pictures per second, and its replay ends as on the desktop |
| A2 | **Touch** | M | *Coin Runner* and *Arena* can be played with fingers. The mouse position follows the first finger, so that menus work without changes |
| A3 | **A good guest** | M | Call, screen lock, turning, back gesture, cut-outs in the screen and low memory are tested; no progress is lost |
| A4 | **3D starts** | L | *Warm by Nightfall* draws correctly with Vulkan on phones with chips of three makers |
| A5 | **3D is fast enough** | L | 30 pictures per second for 20 minutes on a phone from the middle of the market, without getting slower |
| A6 | **Shop** | M | A signed bundle from CI passes Google's checks and the closed test |

**Touch in games.** Lua gets the list of fingers with place and phase. Buttons on the screen are drawn by the game, as an example in a sample: how they look is a rule of the game and not of the engine. `project.json` gets `touch:` bindings, which are a new feature of version 2 files.

**Which phones can do 3D.** Our renderer needs Vulkan 1.2. Of all active devices with Vulkan, 80 % met Google's profile of 2025 and 95 % that of 2021 (numbers of October 2025). Before A4, list the features we really need and count the devices with Google's dashboard. Phones below that can still play 2D games; a 3D game is not offered to them.

## Tests

- CI builds the bundle and starts it in an emulator with a software driver: 2D replays complete, 3D as a smoke test.
- The replays run once a week on real devices, at least one with a Qualcomm, one with an Arm and one with a Samsung or PowerVR chip.
- An emulator with 16 KB pages is part of CI.

## Risks

| Risk | What we do |
|---|---|
| Graphics drivers of phones have faults, and old phones never get new ones | A list of tested devices, a switch for each effect, 2D as the way out |
| Hot phones slow down | Measure for 20 minutes and not for one |
| Many screen shapes | `"fit": "expand"` and safe areas; samples show how |

## To decide

1. The oldest Android version. Proposal: the oldest one with enough Vulkan 1.2 devices for 3D, and SDL's own limit for 2D.
2. Only Google Play, or also packages to download from our releases.
3. Whether the editor should ever run on tablets. Proposal: no.

## Sources

[Target version](https://support.google.com/googleplay/android-developer/answer/11926878) · [16 KB pages](https://developer.android.com/guide/practices/page-sizes) · [Test with 12 people](https://support.google.com/googleplay/android-developer/answer/14151465) · [Sizes](https://support.google.com/googleplay/android-developer/answer/9859372) · [Fee](https://support.google.com/googleplay/android-developer/answer/6112435) · [Vulkan profiles](https://developer.android.com/ndk/guides/graphics/android-vulkan-profile) · [Verified developers](https://developer.android.com/developer-verification) · [SDL on Android](https://wiki.libsdl.org/SDL3/README-android)
