# Nintendo Switch 2

**In short:** not possible at the moment. Nintendo says on its developer page that it takes no requests for access to the Switch 2 kit, and that it will announce when it does. So this plan is about being ready: small, frugal and playable with a gamepad only. Read the [overview](README.md) before it, above all the [rules for consoles](README.md#two-rules-for-consoles).

## What Nintendo asks for

| Subject | What is public |
|---|---|
| Registration | Free, also for a single person of legal age, without a company or an office |
| Access to the Switch 2 kit | **Closed** when this was checked on 31 December 2026 |
| Cost | Only the hardware costs money. The price is shown after registration |
| Software | The development kit, its documents and the graphics interface are confidential |

Some guides on the internet describe an open application for the Switch 2. They contradict Nintendo's own page. Only that page counts.

## What we have

- ARM64 is proven: every replay gives the same game on Apple's processors as on x86-64.
- SDL3 has a port for Switch and Switch 2 that finished games use. It is free under the same licence, but only for people who have signed with Nintendo.
- NRI's makers name a part for the first Switch as possible, not for the Switch 2. Nothing is public.
- 2D games are small: *Coin Runner* has 520 KB, and *Fossil Street* 3.7 MB.

## What is missing

The same large pieces as for the [PlayStation 5](ps5.md): graphics, shaders and the duties of the platform. In addition:

- **Little power.** In the hand the console runs on a battery. The quality `low` is the start and not the exception.
- **Two situations.** The console goes from the hand to the television while the game runs. Picture size and quality have to follow without a restart.
- **Small screen.** Texts that are fine on a monitor are too small in the hand. Games need a setting for the size of the text; the samples do not all have one.
- **Button names.** On Nintendo's pads A and B, and X and Y, are on each other's places. `pad:south` stays the same button, but its label changes ([G3](README.md#groundwork)).

## Milestones

| # | Milestone | Size | Where | Done when |
|---|---|---|---|---|
| W1 | **Register** | S | - | The account at the developer portal exists. Somebody looks at the page once a month |
| W2 | **Groundwork** | see [G1 to G7](README.md#groundwork) | public | A packed game runs with a gamepad only |
| W3 | **A stand-in** | M | public | *Warm by Nightfall* runs with 30 pictures per second on a small ARM64 computer or phone, within the budget of `low` |
| W4 | **Changing while running** | M | public | Size and quality change during the game without a stop, tested on the desktop |
| W5 | **Access** | waiting | - | Nintendo accepts the request, and a kit is here |
| W6 | **Without a picture, then 2D** | L | private | The replays end as on the PC; *Coin Runner* runs in the hand and on the television |
| W7 | **3D** | XL | private | The tests of `gpu` and `render3d` pass on the kit |
| W8 | **Duties, test, shop** | L | private | A game passes Nintendo's test |

W1 to W4 need no approval, and all of them make the Android version and slow PCs better. If Nintendo never opens the access, nothing is lost.

## Questions for the time after signing

1. Which graphics interfaces does the kit offer? One that is close to Vulkan would save most of W7.
2. How do Slang shaders get there?
3. How much memory and time does a game really have, in the hand and on the television?
4. Does a program for the first Switch run well enough on the Switch 2 to be a first step?

## Risks

| Risk | What we do |
|---|---|
| Access stays closed | Do only W1 to W4. No date is promised to anybody |
| 3D is too slow in the hand | 2D games first; 3D only with a budget that W3 has proven |
| A second closed graphics part to look after | Start W7 only when that of the PlayStation 5 or a shared NRI part exists |

## To decide

1. Whether the first Switch is worth a port of its own. Proposal: decide when access is possible, and only for 2D.
2. The first game. A 2D game is the better choice here.

## Sources

[Nintendo on the Switch 2 kit](https://developer.nintendo.com/home/developing-for-switch2) · [Questions and answers](https://developer.nintendo.com/faq) · [SDL on the Switch](https://wiki.libsdl.org/SDL3/README-switch) · [NRI](https://github.com/NVIDIA-RTX/NRI)
