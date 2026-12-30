# The Last Ferry — game design

## Dramatic question

Can a schoolteacher hear every missing name answered before she leaves the village? Amina keeps the register. Rafiq knows the paths. His companion Hasan helps keep the families moving. The register, an umbrella mentioned in a letter and the promise of another school day carry the story.

## Route

The eleven objectives form seven playable sections, each with a restart point. The physical distances set the pace. The guided replay, with its opening skipped, takes about eleven minutes at 60 simulation steps per second.

| Section | Objective and change of pace |
|---|---|
| The register | Walk from the landing to Amina. Step inside the school, recover the book, then compare names. A letter on a crate to the west is optional. |
| The rice fields | Follow the eastern path past a patrol and bring the first household home. |
| The pond | Find the clinic, take its medicine and accompany two more people to school. |
| Market road | Return west, pass the clinic and reach the market. Meet the largest patrol. |
| Rail bridge | Cross the truss bridge on foot to find the last household by the station. |
| The way back | Keep the group together on the eastern track and return to Amina. |
| The last ferry | Accompany the group down the original path, light the lamp and watch the boat leave. |

## Rules

- A small gold mark and its distance show the next waypoint. The paper map shows the way as red strokes and the player as a light diamond. Two thin lines show health and stamina, only while they matter. Near an objective the interaction prompt takes priority.
- The player can sprint, turn off the marked path, go prone, cross water and vault sandbags. Focus is optional. It assists navigation and targeting for players who prefer keyboard-only control.
- Two fictional weapon profiles vary in capacity and cadence. Hits cause a patrol member to seek cover and eventually withdraw. Hasan can intervene. Noise prompts investigation. Sight checks use the world geometry. Health begins to recover after nine quiet seconds.
- A threatened group ducks. A separated group waits. The player must reunite with them to check off a household. Civilians cannot be damaged. There is no kill tally, loot reward or timer.
- Losing all health offers a checkpoint restart. The restart restores health, equipment, objectives and household placement at the beginning of that section. It does not resume a partially played conversation.
- The last lamp starts an in-engine departure. The ending acknowledges the optional letter. The archive separates the fictional journey from the historical setting.

## A place in the rain

The map, the route, the positions of buildings and people and the rules are those of the first version. What changed is how the village looks. One thing is solid that was not: nobody swims or walks through boats any more.

- **Land.** Paths are worn into the ground, with a ridge of grass between the ruts, footprints and puddles. Dykes divide the flooded fields. Banks of mud go down to the pond, the canal and the river. Grass grows from the edges towards the way, never over it.
- **Building.** Mud plinths, woven bamboo and jute sticks, thatch with loose ends, patched iron, limewash with stains. Rooms hold what people would leave behind: beds, bottles, a folding screen and a wash-stand in the clinic, desks, slates and a board in the school, a ticket window and a clock that stopped in the station, pots, baskets, stools, mats and a few hurricane lamps. Tin trunks and tied bundles stand where families wait. Hens and ducks were left behind and go on as always. The market was left in a hurry: a basket lies where it fell, a stove still smokes, lamps burn on the tables, and a dog sleeps on the step. The mosque is part of the village and quiet: no fighting, no pickups, nothing to hide behind inside.
- **Life.** Egrets stand in the fields and sometimes cross the sky, boats rock on the water, drops fall from the eaves after rain, smoke comes from the kitchens, and fireflies come out towards the evening.

### Light tells the story

Each beat asks for its own sky ([weather.lua](scripts/weather.lua)). It only grows darker until the bridge and lighter from there on. Half of each change takes twelve seconds, so nobody sees a switch. The sun turns only at a cut.

| Beats | Air |
|---|---|
| Arrival, the register | Broken clouds, light rain, sun that comes and goes |
| Rice fields | Grey, steady rain |
| The first family walks home | The clouds close |
| Pond, clinic | Grey, the rain grows |
| Market road, rail bridge | The heaviest rain, dark clouds, far lightning; lamps stand out |
| The way back | Rain grows weaker |
| The last ferry, departure | Low warm sun, clear air over the river, lamps and fireflies |

### Title page

The main menu, the pages it opens and the end page show the painting of the man in indigo who watches the boat in the rain. He is never cut off: a higher window loses only leaves at the left, a wider one goes on in the dark colour of that edge. The world behind it is not drawn. The painting fades to black before a film or a chapter begins.

### Films and moments

The arrival lasts 14 seconds in three shots and the departure 18 seconds in three shots. The cuts wait for the voices: the boat leaves only after Amina's line of eight seconds has ended. All films can be skipped. When people talk to each other and the player holds no key, the camera comes closer and shows who speaks. Any key ends this at once. It changes no rule and stops no clock.
