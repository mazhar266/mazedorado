# Xbox Series X and S

**In short:** the console that is closest to us, because it uses a form of Direct3D 12 and Microsoft's tools. A first part can be built today without any approval: the same game as a Windows program with Microsoft's public game kit. Read the [overview](README.md) before this plan, above all the [rules for consoles](README.md#two-rules-for-consoles).

## What Microsoft asks for

| Subject | Rule |
|---|---|
| Programme | ID@Xbox: 18 years or older, or together with a parent; a non-disclosure agreement, a country Microsoft can do business with |
| Steps | Register as a partner, apply, give business data, describe the game and have the idea approved, sign the licence agreements |
| Cost | No fee to apply, to be tested, to publish or to update |
| Hardware | Development consoles after the idea is approved. Microsoft names two weeks as the shortest time from registration to a working setup |
| Software | The game kit (GDK) for Windows is public. The Xbox extensions (GDKX) are only for approved partners and confidential |

An ordinary Xbox in developer mode is no way around this: it runs apps of the older UWP kind, which SDL3 no longer supports.

## What we have

- Direct3D 12 on Windows, tested by CI and measured on an RTX 3060: *Warm by Nightfall* 435 and *1971* 140 to 171 pictures per second.
- SDL3 has its Xbox code in the public release. It needs the closed extensions to be built.
- Shaders are compiled to DXIL already.
- x86-64 as on Windows, and pictures in BC7, which Direct3D 12 hardware of this class reads.
- NRI's makers say that a part for the Xbox is possible, but not public. Approved developers keep it in a private repository.

## What is missing

- **Public:** a build with the GDK for Windows; signing in a user; saved games that follow the user; [going to the background](README.md#groundwork), which a console does all the time
- **Private:** NRI for the Xbox form of Direct3D 12, shaders with the compiler of the closed kit, the package for the console
- **Series S:** it has less memory and a slower graphics chip than the Series X. Every game has to run on both, so the Series S sets the budget

## Milestones

| # | Milestone | Size | Where | Done when |
|---|---|---|---|---|
| X1 | **Windows with the public kit** | M | public | *Warm by Nightfall* starts as a GDK program on Windows, with user and saved games |
| X2 | **Approval** | S, then waiting | - | The agreements are signed, the idea of the game is approved, and a development console is here |
| X3 | **2D starts** | M | private | *Coin Runner* runs on the console with a gamepad, and its replay ends as on Windows |
| X4 | **3D starts** | L | private | The tests of `gpu` and `render3d` pass on the console |
| X5 | **Fast enough** | M | private | 60 pictures per second on the Series S in a suitable size, more detail on the Series X |
| X6 | **Duties of the platform** | L | both | Users, saved games, lost gamepads, stop and resume, error texts as Microsoft's test list asks for |
| X7 | **Test and shop** | M | private | A game passes Microsoft's test |

X2 can begin at any time. What it needs is not an engine but a **game**: a short description, pictures and a plan. So choose the game first.

## Tests

- X1 becomes a job of the public CI.
- The rest needs a private CI with a development console. Its results stay private; the public side only learns "passed" or "failed", if the agreement allows even that.

## Risks

| Risk | What we do |
|---|---|
| The idea of the game is not approved | Apply with a finished vertical slice and not with an engine |
| Changes in this repository break the private part | The private CI builds every state of `main`; the interface of `gpu` changes only with a note |
| NRI for the Xbox has to be written by us | It is the same interface as on Windows, so much of the public part should fit. Ask NVIDIA and other approved users first |

## To decide

1. The first game for the Xbox.
2. Who signs: a person or a company.
3. Xbox One. Proposal: no. It is much slower and would set the limits for every game.

## Sources

[ID@Xbox](https://developer.microsoft.com/en-us/games/publish) · [Onboarding](https://devdocs.xbox.com/home/onboarding) · [Public GDK](https://github.com/microsoft/GDK) · [SDL and the GDK](https://wiki.libsdl.org/SDL3/README-gdk) · [NRI](https://github.com/NVIDIA-RTX/NRI)
