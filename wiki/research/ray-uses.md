---
title: Ray uses beyond shadows
tags: [research, sh4, rays, sound, aica, gameplay]
updated: 2026-12-06
sources: [wiki/hardware/ledger-sh4.md, wiki/hardware/ledger-aica.md, wiki/research/depth-shading-ideas.md, wiki/research/sound-chip-precompute.md, demo/psm/bench/ray_kernels.h]
---
# Ray uses beyond shadows

**What you will learn:** what else the town's grid rays can do besides sun shadows: sound, AI sight, culling, picking, projectiles, ground probes, wind and occlusion. For each use: how many rays per frame it needs, what that costs by our measured ray and ray-triangle rows, what the sound chip side needs, and the test that would prove it.
**For:** anyone planning the game side of a scene that already has the height grid, and the owner choosing the next ray spike (a small one-off test program). Research, not a recipe.

**Status: ideas only.** Nothing on this page was built or run as a use. Every cost is **DERIVED** (arithmetic on MEASURED rows), and every use is **ESTIMATE** or **OPEN** until it has its own console row. The [status legend](../STRUCTURE.md#status-legend) explains these words.

**What a "grid ray" is.** The town keeps a height grid: a 64 × 64 table with one byte for each 1.5 m square of ground. A ray here is a line walked cell by cell through that grid, to see whether something tall is in the way. We built the walk to find out whether a point is in the sun's shadow. This page asks what else the same walk could answer. Costs are given in SH-4 clock cycles (the SH-4 is the main processor). At 200 MHz, 1 ms is 200,000 cycles.

## The measured pieces

Every cost on this page is built from these rows of the hardware ledger. All were measured on one console in one run on 2026-11-25.

| Row | What it measured | Used here as |
|---|---|---|
| [SH4-052](../hardware/ledger-sh4.md#ray-bench-run-one-thesis-p1-p2-p9) | A ray through the 64 × 64 byte grid, with the grid in the cache (the SH-4's fast memory). It costs about 22 cycles for each cell the ray crosses (the per-cell cost, C_step, measured 22.07 to 22.21) and 71 to 74 cycles to set the ray up. Whole rays, by the number of cells n they cross: n = 1 takes 94 cycles, n = 8 takes 248, n = 24 takes 602, n = 48 takes 1,133 and n = 64 takes 1,486. | A ray that crosses n cells costs about **74 + 22.2 × n cycles**. Where n matches a measured whole ray, the measured figure is used. |
| [SH4-053](../hardware/ledger-sh4.md#ray-bench-run-one-thesis-p1-p2-p9) | A batch (a slice) of 1,024 receivers, each sending one ray: 540 to 563 cycles for each ray. A grid that is not yet in the cache (a cold grid) adds 46 to 47 us to a slice. Mixing the rays into the vertex transform adds 89 to 117 cycles for each ray. | The cost of a sun ray from a real receiver, and the penalties for a cold start and for mixing |
| [SH4-055](../hardware/ledger-sh4.md#ray-bench-run-one-thesis-p1-p2-p9) | A receiver tested against a character proxy (a simple stand-in shape for a character): 137.87 cycles for each pair, with early outs (checks that stop as soon as the answer is known) | Tests against movers, which the grid does not hold |
| [SH4-059](../hardware/ledger-sh4.md#ray-bench-repeat-and-clock-repeat-of-run-one-the-clock-the-ray-triangle-test) | The repeat of the grid walk in the second ray bench run, Ray bench, repeat and clock [ray2]: eight more fits of the same line, with C_step 22.09 to 22.20 and C_setup (the setup cost) 70.99 to 76.04 | The same line holds over two runs |
| [SH4-066](../hardware/ledger-sh4.md#ray-bench-repeat-and-clock-repeat-of-run-one-the-clock-the-ray-triangle-test) | A ray against a triangle, with no divide, and 96 triangles in the cache: 33.16 cycles for a test prepared for one direction, and 62.49 for any direction, both with early outs | Group D below |

**The grid** ([`ray_kernels.h:8-13`](../../demo/psm/bench/ray_kernels.h)) has 64 × 64 cells of 1.5 m, so it is 96 m on a side. Each cell holds one byte: the height of the tallest thing that casts a shadow there, in steps of 28 m / 255. The value 28 m (`TOWN_RAY_H`) is the height of the tower's roof ([`town_ray_data.h:19`](../../demo/psm/town_ray_data.h)). A rising ray stops when it clears 28 m or leaves the grid. The cell test is conservative: a cell blocks the ray if the cell's height is above the ray's height at the point where the ray enters the cell.

**What the grid cannot do**, for every use below:

- It is a height field, so it has no overhangs, no ceilings, no rooms and no doors. A use that needs inside spaces needs another structure.
- It holds static shadow casters only. People and hens are not in it, so test them with the proxy pairs (SH4-055).
- At 1.5 m for each cell, a post or a thin wall is either a whole cell or nothing.
- The conservative test errs toward "blocked". That is right for shadows, and a little pessimistic for sight and sound.
- All the costs are for a warm grid, meaning the whole 4 KB grid already sits in the operand cache (the SH-4's small fast data cache). The first ray of a frame, after other work has used the cache, pays a cold start of at most about 47 us (SH4-053).

## Group A: the measured kernel as it is

These rays rise from a point in a fixed direction until they clear the tallest shadow caster, exactly as the bench's sun rays do. Only the direction changes, so the cost for each ray is the measured one. Each use is still ESTIMATE until it is timed in its own loop.

| # | Use | What it gives | Rays per frame | Cells per ray | Cycles per frame (DERIVED) | ms | Sound chip side | Test that would prove it | Status |
|---|---|---|---|---|---|---|---|---|---|
| RU1 | **Sky openness at the listener** (a reverb probe) | How enclosed the listener is: a street between tall houses, or an open square. It sets how much reverb is mixed in (the wet level) and how long the reverb lasts. | 8 (in 8 compass directions, each rising at 20° above the horizontal), every 4th frame | At most 51 (climbing 28 m at 20° covers 77 m along the ground) | 8 × (74 + 51 × 22.2) = 9,648. Spread over 4 frames, that is 2,412 per frame. | 0.048 (0.012 per frame) | One or two register writes whenever the result changes: the DSP's send level or a reverb coefficient. A reverb program on the DSP and the silent DSP blur idea (S1) cannot both use the DSP at once. Whether a muted DSP still runs is [Q59](../open-questions.md). | On the host: the open fraction along a walk through the town, compared with a picture of the grid. On the console: the 8 rays timed inside a game frame. | ESTIMATE |
| RU2 | **Wind shelter map**, baked at load (worked out once, ahead of time) | One byte for each cell: how sheltered the cell is from one wind direction. It drives the motes (drifting specks), mist drift, cloth and grass sway, and the level of the wind noise. | 0 per frame; 4,096 once at load (one for each cell) | At most 64 (at 10° the ray leaves a row of the grid before it clears 28 m) | 4,096 × 1,486 = 6.09 million, once for each wind direction | 30 at load; 243 for 8 directions | The wind sound's level, taken from the listener's cell: one level write when it changes | On the host: the map compared with the grid. On the console: the bake timed once. | ESTIMATE |
| RU3 | Ambient occlusion for each vertex (darkening where a vertex is hemmed in by nearby surfaces) | Idea [X5](depth-shading-ideas.md#ideas-from-console-results-measured-edges-and-punch-through-route-c4b-ray-bench-run-one-ray1-town-2026-11-25) | 8 for each vertex | 6 | 1,650 for each vertex | 8.2 us for each vertex | — | The test given for X5 | ESTIMATE |
| RU4 | Contact darkening for movers (a dark patch where a moving character or object comes close to a surface) | Idea [X6](depth-shading-ideas.md#ideas-from-console-results-measured-edges-and-punch-through-route-c4b-ray-bench-run-one-ray1-town-2026-11-25) | One for each vertex near a mover | At most 4 | 160 for each vertex; for 500 vertices, 80,000 | 0.4 | — | The test given for X6 | ESTIMATE |
| RU5 | Sun shafts in mist | Idea [X8](depth-shading-ideas.md#ideas-from-console-results-measured-edges-and-punch-through-route-c4b-ray-bench-run-one-ray1-town-2026-11-25) | 972 | The same as for the sun's rays | 972 × 554 = 0.54 million | 2.7 | — | The test given for X8 | ESTIMATE |
| RU6 | **Sun visibility of a sound source or a mover** | Whether a person stands in sun or in shade: a gameplay flag (for stealth or heat), or a cue for a sound (birdsong in the sun, a drip in the shade) | One for each mover; 12 movers | The same as for the sun's rays | 12 × 563 = 6,756 | 0.034 | A level change for a source when its flag flips | On the host: the flags compared with the shadow picture. On the console: the 12 rays timed. | ESTIMATE |

## Group B: the same walk to a target point

These rays run from one point to another (from an eye to a target, or from a sound source to the listener) and stop at the target, instead of stopping at the tallest shadow caster. The inner step is the same (compare the height, then step to the next cell), so we ESTIMATE the same 22 cycles for each cell. The setup and the test for the end of the ray differ. So the code needs a variant of the kernel (the measured routine), its own host test against a reference, and one console measurement. In this group, n is the number of cells between the two points. 64 cells is 96 m along a row, which is the width of the grid.

| # | Use | What it gives | Rays per frame | Cells per ray | Cycles per frame (DERIVED) | ms | Sound chip side | Test that would prove it | Status |
|---|---|---|---|---|---|---|---|---|---|
| RU7 | **Occluded sound** (expands idea [X7](depth-shading-ideas.md#ideas-from-console-results-measured-edges-and-punch-through-route-c4b-ray-bench-run-one-ray1-town-2026-11-25)) | A source behind a building is quieter and duller. Three rays for each source (from the source to each ear and to the head) make the change soft as the source passes a corner. | 16 sources × 3 = 48, at 15 Hz (every 4th frame) | At most 64 | 48 × 1,486 = 71,328 in the worst case. Spread over 4 frames, that is 17,832 per frame. | 0.36 worst case; 0.09 per frame | A level and a filter cutoff for each source, written when the result changes. The pan (left-right position) comes from the direction alone and needs no ray. That is two to three register writes for each source, 4 bytes at a time ([AICA-011](../hardware/ledger-aica.md)), with a wait on the G2 FIFO (the queue of pending writes) after every 8 writes ([AICA-012](../hardware/ledger-aica.md)). The voice registers for pan, level, filter and send are not yet in the ledger, and the cost of one write is not measured ([Q65](../open-questions.md)). | On the host: the levels along a walk past a corner. On the console: the rays and the register writes timed in a game frame, and listened to. | ESTIMATE |
| RU8 | **AI line of sight** | Can a guard see the player? Can a hen see the fox? The height of the eye and of the target set the ray's slope. | 8 watchers, one ray each, every frame | At most 64 | 8 × 1,486 = 11,888 | 0.06 | — | On the host: sight compared with a picture of the grid. On the console: timed. | ESTIMATE |
| RU9 | **Camera collision and picking** | A third-person camera pulled in when a wall is between it and the player; what the pointer or the aim is pointing at | 1 to 2 | At most 64 | At most 2,972 | 0.015 | — | On the host: the hit cell compared with a reference | ESTIMATE |
| RU10 | **Projectile paths** | A bullet, arrow or thrown stone, tested against buildings over the distance it moved in this frame. An instant-hit shot (hitscan) is tested as one long ray. | 32 projectiles, one ray each of at most 4 cells; or 4 hitscans of at most 64 cells | At most 4 (or at most 64) | 32 × (74 + 4 × 22.2) = 5,210; hitscan: 4 × 1,486 = 5,944 | 0.026; 0.030 | A hit sound: one key-on (the command that starts a voice playing), with level and pan taken as RU7 takes them | On the host: the hits compared with a reference stepper | ESTIMATE |
| RU11 | **Visibility culling against buildings** | An object hidden behind a building is not sent to the TA (the PVR's tile accelerator, which takes in the triangles). A ray runs from the eye to the top of the object's bounds, and if it is blocked, the object is skipped. | 64 objects | At most 64 | 64 × 1,486 = 95,104 in the worst case | 0.48 worst case | — | On the host: the number of objects culled and of TA vertices saved over a walk. It pays only when the culled objects would cost more than 0.48 ms to send. The town sends 27,000 TA vertices per frame on route A ([PVR-108](../hardware/ledger-pvr.md#town-scene-hud-photos)). | ESTIMATE |

## Group C: a single cell, no walk

| # | Use | What it gives | Reads per frame | Cycles per frame (DERIVED) | ms | Sound chip side | Test that would prove it | Status |
|---|---|---|---|---|---|---|---|---|
| RU12 | **Footstep and ground probes** | The ground height under a foot (and, with a second byte grid, the material: cobbles, grass, snow). It serves the choice of footstep sound, foot placement and a dust puff. | 12 movers × 2 feet = 24 | 24 × 94 = 2,256, an upper bound (the cost of a whole 1-cell ray, SH4-052) | 0.011 | One key-on for each step: the sample chosen by material, with level and pan taken as RU7 takes them | On the host: the heights under a walk, compared with the grid. The material grid is a new table and is not measured. | ESTIMATE |

## Group D: rays against triangles

The repeat run of the ray bench, Ray bench, repeat and clock [ray2], timed a shadow ray against triangles with no divide ([SH4-066](../hardware/ledger-sh4.md#ray-bench-repeat-and-clock-repeat-of-run-one-the-clock-the-ray-triangle-test)). The cost is **33.16 cycles for each test** when every ray shares one direction and each triangle is prepared once for that direction (64 bytes for each triangle). It is **62.49** cycles for any direction. Both are measured with early outs and with 96 triangles in the cache.

Triangles can hold what the grid cannot: overhangs, arches, inside spaces and the movers' own shapes. A ray's cost is the number of tests it needs, times the cycles for one test. How many triangles a ray must test depends on bins (lists of the triangles near a place) that are not built or measured. The town's host count is 18 tests for a model vertex's ray (TOWN-060), and the bench's own scene has 89.2. All rows are ESTIMATE.

| # | Use | What it gives | Rays per frame | Tests per ray | Cycles per frame (DERIVED) | ms | Sound chip side | Test that would prove it | Status |
|---|---|---|---|---|---|---|---|---|---|
| RU13 | **Picking and aim against a mover's mesh** | The exact part hit (head, arm, a hen's wing), after the grid (RU9) and a bounding sphere say the ray is near | 1 to 2 | At most 100 (a whole small mesh) | 2 × 100 × 62.49 = 12,498 | 0.062 | A hit sound for each part | On the host: the part hit compared with a reference. On the console: timed. | ESTIMATE |
| RU14 | **Bullets against movers' meshes** | Hits on people and hens, which the grid does not hold. The grid handles buildings (RU10). | 32 near a mover | 18 | 32 × 18 × 62.49 = 35,994 | 0.18 | As for RU10 | On the host: the hits compared with a reference stepper | ESTIMATE |
| RU15 | **Sound occlusion with triangles** | RU7 inside spaces, under arches and overhangs, and through a doorway: the cases the height grid gets wrong | 16 sources × 3, at 15 Hz | 18 | 48 × 18 × 62.49 = 53,991. Spread over 4 frames, that is 13,498 per frame. | 0.27; 0.067 per frame | As for RU7 | As for RU7, in a scene with an arch or a room | ESTIMATE |
| RU16 | **Rain and snow cover** (the prepared form of the triangle test) | Which ground points lie under eaves, awnings and arches, so that they stay dry in rain, stay bare in snow and get no splashes. Rain falls in one direction, so every ray shares that direction, as the sun's rays do. The result feeds the deform grid (`sh4der_deform.h`, which puts snow only where it falls), a darkening for wet ground, and where splashes start (sparks, motes). | 0 per frame; 6,305 ground points (TOWN-066), once at load or when the wind turns the rain | 18 | 6,305 × 18 × 33.16 = 3.76 million, once | 18.8, once | Rain on a roof against rain on the ground: two sound loops, with a level for each set by how much cover is over the listener | On the host: the cover map compared with a picture of the town. On the console: the bake timed once. | ESTIMATE |
| RU17 | **Static lamp occlusion** | The pool of light under a street lamp (`sh4der_pool.h`), cut off by a wall or a cart: rays run from ground points to the lamp. Every ray has its own direction, so these are the any-direction tests. A lamp that does not move, with casters that do not move, is baked (worked out ahead of time) once. | 0 per frame; 200 ground points for each lamp, at load | 18 | 200 × 18 × 62.49 = 225k for each lamp | 1.1 for each lamp, once | — | A host picture; one lamp's bake timed | ESTIMATE |

**What triangles do not pay for.** Contact darkening round a mover, worked out from the mover's own triangles, costs 18 tests × 33.16 = 597 cycles for each receiver. A pair of a receiver and a proxy costs 137.80 ([SH4-064](../hardware/ledger-sh4.md#ray-bench-repeat-and-clock-repeat-of-run-one-the-clock-the-ray-triangle-test)). So keep the proxies for movers (X6 and [X10](depth-shading-ideas.md#ideas-from-console-results-measured-edges-and-punch-through-route-c4b-ray-bench-run-one-ray1-town-2026-11-25)), and use triangles for static shapes the grid cannot hold.

**The bake.** The bake of the sun's shadows (TOWN-063) was costed at an assumed 50 cycles for each test. With the prepared form, the measured figure is 33.16. That gives about 28 ms for one sun position with the proxies' test count, and 96 ms with the screen mesh's test count (host counts; `RAY2_RESULTS_junior.md:116-133`). Rain has its own direction, so RU16 prepares the triangles again. The unit of work is one preparation for each direction, shared by every use that has that direction.

**Caveat.** The 33 and 62 cycle figures are for 96 triangles that all sit in the cache. The town's 1,162 triangles, once prepared, take 74 KB, which is more than the 16 KB operand cache. Either sort them into bins and keep the bins a ray visits together, or measure the cache misses (TOWN-085).

## A frame of game rays, added up

Suppose one frame of a game runs seven of these uses together: the reverb probe (RU1), occluded sound (RU7), AI line of sight (RU8), camera collision (RU9), projectile paths (RU10), sun visibility of movers (RU6) and ground probes (RU12). Adding up the per-frame figures from the rows above gives 2,412 + 17,832 + 11,888 + 2,972 + 5,210 + 6,756 + 2,256 = **49,326 cycles, about 0.25 ms** (DERIVED, ESTIMATE). Add a cold start of at most about 0.05 ms (SH4-053).

That is 0.44 % of the town's 55.6 ms frame at 18 frames per second ([PVR-108](../hardware/ledger-pvr.md#town-scene-hud-photos)), and 1.5 % of a 16.7 ms frame at 60 frames per second. The culling of RU11 adds up to 0.48 ms. RU3 to RU5 are shading uses, and they have their own budgets.

Where to run them: batch them in one block, and do not mix them into the vertex transform. Mixing cost 89 to 164 cycles for each ray over two runs (SH4-053, SH4-062; idea [X9](depth-shading-ideas.md#ideas-from-console-results-measured-edges-and-punch-through-route-c4b-ray-bench-run-one-ray1-town-2026-11-25)). If the wait for the PVR's render-done signal can be cut ([X4](depth-shading-ideas.md#ideas-from-console-results-measured-edges-and-punch-through-route-c4b-ray-bench-run-one-ray1-town-2026-11-25), [Q53](../open-questions.md)), the rays fit in that gap.

## The sound chip side

- **What needs no ray.** A source's pan and its level by distance come from its position relative to the listener. That is arithmetic on the SH-4 and needs no grid.
- **What a ray adds.** Occlusion (RU7) lowers a source's level and its filter cutoff. The room probe (RU1) sets the reverb's wet level (how much reverb is mixed in).
- **How the changes get there.** Every change is a register write from the SH-4 across the G2 bus, 4 bytes at a time (AICA-011), with a wait on the FIFO after every 8 writes (AICA-012). G2 DMA runs at 5.0 to 5.7 MB/s ([AICA-020, AICA-021](../hardware/ledger-aica.md)), but a few register writes are not a DMA job. Write only when a value changes, not every frame.
- **An idea, ESTIMATE:** the SH-4 writes each source's target level and cutoff into sound RAM once for each update. The ARM (the sound chip's own processor) then moves the voice registers toward those targets, in small steps, on its own timer ([AICA-027](../hardware/ledger-aica.md); [S2](sound-chip-precompute.md#ideas)). That smooths the steps, so there is no zipper noise (the clicking you hear when a level jumps), and it keeps the register writes of each tick off the G2 bus. It rests on the ARM's speed ([Q28](../open-questions.md), [Q30](../open-questions.md)), which is not measured.
- **The DSP.** A reverb program is the DSP's normal job. The silent blur ideas (S1, S5) would also need the DSP, and the DSP runs one program at a time. Sending a voice's output into the DSP costs no CPU time ([AICA-030](../hardware/ledger-aica.md)).
- None of the sound chip ideas S1 to S9 ([sound chip](sound-chip-precompute.md#ideas)) runs rays on the sound chip. The rays stay on the SH-4, where the grid is.

## Open

- The point-to-point kernel (group B) is not written. Write it beside the sun kernel in [`ray_kernels.h`](../../demo/psm/bench/ray_kernels.h), test it against a C reference on the host, and time it on a console.
- The voice registers for pan, level, filter and send are not yet FACT rows from the AICA manual, and the cost of one SH-4 register write across G2 is not measured ([Q65](../open-questions.md)).
- Nobody has checked whether a game frame keeps the grid warm. Time RU1 to RU12 together, after a frame's other work.
- RU12 needs a material grid: either a second byte for each cell, or the top bits of the height byte (which costs height range).

## Related

- [Depth shading ideas: ideas from console results](depth-shading-ideas.md#ideas-from-console-results-measured-edges-and-punch-through-route-c4b-ray-bench-run-one-ray1-town-2026-11-25) (X4 to X10)
- [The sound chip as a precompute unit](sound-chip-precompute.md)
- [SH-4 ledger: ray bench ray1](../hardware/ledger-sh4.md#ray-bench-run-one-thesis-p1-p2-p9)
- [AICA ledger](../hardware/ledger-aica.md)
- [The shadow thesis](../shadows/thesis.md)
