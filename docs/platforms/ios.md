# iPhone and iPad

**In short:** the second platform, after Android, whose touch and package work it uses again. The graphics part is different from what we have: not Vulkan through MoltenVK, but Apple's own Metal. That work also helps the Mac. Read the [overview](README.md) before this plan.

## What Apple asks for

| Subject | Rule |
|---|---|
| Computer | A Mac with Xcode 26 or newer; without it nothing can be built or sent in |
| Account | 99 US dollars each year. A company also needs a D-U-N-S number, a person does not |
| Trying on your own device | Free with an Apple account, but the app stops after 7 days and has to be installed again |
| Built with | The iOS 26 development kit; the app may support older versions, at least iOS 13 |
| Code | Everything is inside of the app. It may not download code that changes what the app does. Lua scripts inside of the package are fine; hot reload over the network and shops with new scripts are not |
| Size | 4 GB unpacked, 500 MB of it program code |

## What we have

- SDL3 runs on iOS 11 and newer, and draws 2D with Metal. Jolt lists iOS.
- ARM64 and Apple's graphics are tested on the Mac by CI on every change.
- Lua is an interpreter and makes no machine code, which Apple forbids. The library has a setting for iOS (`LUA_USE_IOS`).

## The graphics question

Today the Mac uses Vulkan through MoltenVK. Two facts speak against taking that to the iPhone:

- NRI switches Vulkan off for iOS. Its way is its own Metal 4 part, which needs iOS 26.
- Khronos has deprecated MoltenVK. Volunteers keep it alive. The follower, KosmicKrisp, is for Macs with macOS 26; for iOS it is announced without a date.

In June 2026, 79 % of all iPhones used iOS 26, and 86 % of those from the last four years. It will be more when we are ready.

**Proposal: Metal 4 through NRI, iOS 26 as the minimum for 3D.** First on the Mac, where it is easier to look for faults, then on the phone. 2D games draw through SDL and can support much older versions.

Shaders are the open point. NRI expects Metal libraries that follow its own rules for bindings. There are two ways, and a prototype has to choose: Slang writes Metal directly, or the DXIL of the Windows build is converted with Apple's converter while the engine is built.

## What is missing

- Metal in `engine/gpu`, and Metal shaders in `cmake/MazeShaders.cmake`
- Touch, files in the package, going to the background: the same as for [Android](android.md)
- ASTC pictures. Only newer iPhones can also read BC7, so a game cannot count on it
- Signing in CI, with keys that never appear in a log

## Milestones

| # | Milestone | Size | Done when |
|---|---|---|---|
| I1 | **2D starts** | M | *Coin Runner* runs on a real iPhone with fingers and with a gamepad, and its replay ends as on the desktop |
| I2 | **Metal on the Mac** | L | All tests of `gpu` and `render3d` pass with NRI's Metal on macOS 26, with the same pictures as through MoltenVK |
| I3 | **3D starts on the phone** | M | *Warm by Nightfall* draws correctly on an iPhone and an iPad |
| I4 | **A good guest** | M | Call, lock, turning, safe areas, low memory and the silent switch are tested; no progress is lost |
| I5 | **3D is fast enough** | L | 30 pictures per second for 20 minutes on the oldest iPhone with iOS 26, 60 on a new one |
| I6 | **Shop** | M | A test version through TestFlight, then a review passed by Apple |

I2 is useful without a phone: it removes MoltenVK from the Mac package, at least for macOS 26 and newer. Older Macs keep it as long as it works.

## Tests

- CI runs the 2D replays in the simulator. 3D is tested on Macs and real devices, because NRI's Metal part has fewer abilities in the simulator.
- The replays run on one old and one new iPhone before each release.

## Risks

| Risk | What we do |
|---|---|
| NRI's Metal part is young | I2 first; if it fails, look at KosmicKrisp again |
| Apple refuses the app during review | Send in a small finished game first, not a player for any project |
| The minimum of iOS 26 leaves people out | 2D games are not affected; count again before I6 |

A general "Mazedorado player" that opens any project is not planned for the App Store. Each game is an app of its own.

## To decide

1. Metal through Slang or through Apple's converter: after a prototype in I2.
2. Who owns the Apple account: a person or a company. It is the seller that customers see.
3. Apple TV. Proposal: later, it is close to iOS but needs a gamepad.

*1971* and *Skyhop* have the GPL 3, which has [led to programs being removed](https://www.computerworld.com/article/1347653/gplv2-blocks-vlc-from-apple-s-app-store.html) from the App Store in the past. See [which game goes first](README.md#which-game-goes-first).

## Sources

[Requirements](https://developer.apple.com/news/upcoming-requirements/) · [Review rules, 2.5.2](https://developer.apple.com/app-store/review/guidelines/) · [Memberships](https://developer.apple.com/support/compare-memberships/) · [Enrolment](https://developer.apple.com/support/enrollment/) · [Sizes](https://developer.apple.com/help/app-store-connect/reference/maximum-build-file-sizes/) · [Share of iOS versions](https://developer.apple.com/support/app-store/) · [Vulkan on Apple](https://www.khronos.org/blog/from-portability-to-conformance-a-new-chapter-for-layered-vulkan-on-apple) · [NRI](https://github.com/NVIDIA-RTX/NRI) · [Metal features](https://developer.apple.com/metal/capabilities/)
