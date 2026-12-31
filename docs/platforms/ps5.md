# PlayStation 5

**In short:** possible, but the largest graphics job of the five, and nothing can be built before Sony has approved us. This plan therefore says what to prepare, what to ask for, and in which order to go on afterwards. Read the [overview](README.md) before it, above all the [rules for consoles](README.md#two-rules-for-consoles).

## What Sony asks for

| Subject | What is public |
|---|---|
| Programme | Registration as a partner at [PlayStation Partners](https://partners.playstation.net/). Not every country is on the list, so look there first |
| Game | The idea of the game has to be accepted |
| Hardware | In 2022 Sony began to lend one development kit and one test kit free of charge to new partners whose idea was accepted, for up to two years. Ask whether this still holds |
| Software | The development kit, its documents and everything about the graphics interface are confidential |
| Company | Public sources disagree about whether a single person is enough. Ask Sony |

## What we have

- An x86-64 processor as in a PC, so replays should give the same game.
- SDL3 has a port that finished games use. It is free under the same licence, but only for people who have signed with Sony; its maintainer gives access.
- Jolt supports a console that it calls "Platform Blue". The missing file is in that console's developer forum.
- NRI's makers say that a part for the PlayStation 5 is possible. It is not public, and approved developers maintain it themselves.
- The engine draws through one module, `gpu`. Nothing else knows a graphics interface, so this is the only place that has to change.

## What is missing

- **Graphics:** a complete second home for `gpu`, on Sony's own interface. If no approved developer shares an NRI part, we write it: size XL.
- **Shaders:** Slang has no public way to this console. Under the agreement, ask Sony and the makers of Slang what exists. If there is nothing, our Slang files have to be translated, and that must happen by a tool and not by hand, or both versions drift apart.
- **2D:** `SDL_Renderer` is what 2D projects draw with. Ask whether the closed SDL port has it. If not, 2D projects use the 2D part of `render3d`, which exists already.
- Users, saved games, trophies, and the behaviour that Sony's test list asks for.

## Milestones

| # | Milestone | Size | Where | Done when |
|---|---|---|---|---|
| S1 | **Groundwork** | see [G1 to G7](README.md#groundwork) | public | A packed game runs without keyboard, mouse, command line and ordinary folders |
| S2 | **Approval** | S, then waiting | - | Partner agreement, accepted game, development kit |
| S3 | **Answers** | S | private | The questions below have an answer, and this plan has a private second part with sizes |
| S4 | **Without a picture** | M | private | Engine, Lua, physics and sound run on the kit; all replays end as on the PC with `--draw-every 0` |
| S5 | **2D** | M or L | private | *Coin Runner* runs with picture, sound and gamepad |
| S6 | **3D** | XL | private | The tests of `gpu` and `render3d` pass on the kit |
| S7 | **Fast enough** | L | private | *Warm by Nightfall* runs with 60 pictures per second in 4K, drawn smaller and enlarged |
| S8 | **Duties, test, shop** | L | private | A game passes Sony's test |

S4 is the cheapest real proof. It needs no graphics at all, and it shows early whether the C++ library of the kit has what we use: C++20, exceptions, threads.

## Questions for the time after signing

1. Does somebody already have an NRI part for this console, and may we use it?
2. How do Slang shaders get there?
3. Does the closed SDL port have `SDL_Renderer`, sound and gamepads with their special functions?
4. Which parts of the C++ library are missing?
5. May the engine tell its users in public that a PlayStation 5 port exists?

## Risks

| Risk | What we do |
|---|---|
| Graphics and shaders cost more than the port brings in | Decide after S3 and again after S4. Both are cheap compared with S6 |
| A studio that only ports is faster | Compare the price of such a studio with S5 to S8 before starting them |
| Something secret slips into the public repository | Separate repositories, separate CI, and a person who looks at every change that goes from private to public |

## To decide

1. The first game. Without one, there is no approval.
2. Do it ourselves or with a porting studio: after S3.
3. PlayStation 4. Proposal: no.

## Sources

[Hardware loan of 2022](https://sonyinteractive.com/en/news/blog/complimentary-development-hardware/) · [SDL on the PS5](https://wiki.libsdl.org/SDL3/README-ps5) · [NRI](https://github.com/NVIDIA-RTX/NRI) · [Jolt](https://github.com/jrouwe/JoltPhysics)
