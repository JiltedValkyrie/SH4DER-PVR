---
title: "Small world [world bound]: draw only what is inside the walls"
tags: [method, psm, ground, camera, prototype]
updated: 2026-11-28
sources: [demo/psm/psm_scene.h (PSM_WORLD_BOUND, psm_bound_rows_, psm_bound_cells_), demo/psm/tools/bake_square.py (--closed), demo/psm/psm_town.h (PSM_TOWN_CLOSED), demo/psm/psm_dc.c (PSM_WORLD_DEFAULT), demo/psm/psm_viewcost.h (VC_BOUND), demo/psm/test/psm_bound_test.c, demo/psm/turncost/build.py (--bound), Makefile (SQUARE=closed), README.md "The shadow demo's small world (the closed square)", demo/psm/test/psm_gsize_test.c, README.md "The shadow demo's ground size"]
---
# Small world [world bound]: draw only what is inside the walls

**What you will learn:** why a walled place should not draw a world beyond its walls, how the shadow demo cuts its ground, its shadow map and its mesh down to the square, what that saves, and what is still unproven.
**For:** a programmer whose level is a closed place (a courtyard, an arena, a room, a walled town) and whose ground or terrain reaches far past what the player can see.

> **In plain words.** The shadow demo's square has walls 6 m high, and the camera is 1.7 m off the ground. Nobody standing inside can see ground outside the walls. The old demo still laid out ground to 92 m in every direction, and fitted its shadow map to everything the camera could see out to 70 m. The small world shuts the square's two gaps with gates and stops the ground at the walls. The shadow map then covers only the square, so the same map gives finer shadows. A little fog softens the far walls. Inside the walls the picture is the same.

## Try this first

1. Build the closed square: `make ... SQUARE=closed`, or `python -I demo/psm/turncost/build.py --tag <new tag> --ship --keep --bound --elf-only` for the view cost test. NOT RUN on a console.
2. Turn the cut on: `PSM_WORLD_DEFAULT` = 0 in `demo/psm/psm_dc.c` is the default (off). Give `-DPSM_WORLD_DEFAULT=1u` (the bit `PSM_WORLD_BOUND` = 1) to start with it on. In the view cost test it is stage option `VC_BOUND` = 512. NOT RUN.
3. Keep the fog that comes with it: `PSM_BOUND_DIST_I` = 10, so DRAW DISTANCE is `psm_dist_m[10]` = 75 m, with the fog rising from 32 m (0.43 of it). ESTIMATE: chosen so that the farthest thing, the keep's top, is 64 m from the walk and stays in view.
4. Compare it with the open square on the same disc: `turncost-t5-keep` (open) against `turncost-t6-bound` (closed, cut). NOT RUN.

## What it looks like

- The north gate and the south street are shut by wooden gates 4.5 m high. There is no view down the street.
- A light fog on the far walls and on the keep. Nearby things have none.
- Sharper ground shadows. The map covers about 28 x 31 m instead of the view's ground.
- The ground, its baked occlusion and its colours inside the walls are unchanged.

## What it does

**The closed bake** (`bake_square.py --closed`, `SQUARE=closed`):

- **Gates.** A door is set in each gap's reveal. It is also a shadow caster, so the sun does not shine through a shut gate.
- **Routes.** The walk ends inside the south wall (story z -15.5). The porter comes in at the north gate and leaves at the south gate (`psm_town.h` under `PSM_TOWN_CLOSED`).
- **Faces nobody sees** are left out of the drawn mesh:
  - Tops above the eye on solid pieces (walls, towers, gate towers, buttresses, the colonnade slab): 398 triangles. Their own body hides them from below.
  - Faces of solid pieces that turn away from every eye position in the walk: 358 triangles.
  - Parts outside the walls that sit under every line of sight over them: 46 triangles. The test uses the lowest wall top, 4.5 m.
  - The first two rules apply only to faces whose outward side was given in the bake. The PVR's culling is off in this demo, so the order of a triangle's corners says nothing about which side is seen.
- **Casters.** All of them stay. The keep and the corner towers shade the square from outside it.
- **The header** says what can be seen: `PSM_TOWN_BOUND_X0` .. `PSM_TOWN_BOUND_ZS1`, the walls' outer faces.

**The cut** (`PSM_WORLD_BOUND`, `psm_frame_t.world_opt`; only on a scene with `bound_ok`):

- **Rings.** The ground is rings round the camera. They now end where the window's farthest ray leaves the bound, instead of at `PSM_ROW_END` (92 m). The farthest point is at one of the window's two edge rays, or at a corner of the bound between them.
- **Cells.** A cell that cannot touch the bound is never placed or sent. A ground point that no kept cell uses is not placed, gets no route A map coordinates, and is not compared against the route B map.
- **Near the camera** the 0.25 m rings are kept as they were. It is the same lattice, so a route B shadow edge does not crawl.
- **Shadow map.** The uniform map is fitted to the bound's eight corners over the route's slab (`PSM_TOWN_SLAB_A` = 0.5 m, `PSM_TOWN_SLAB_B` = 13 m), not to the view out to `PSM_FAR` (70 m). It does not move while the camera turns. The perspective (warp) map keeps the view's fit, because its points must be in the view.

Version: PROTOTYPE, host tested (`demo/psm/test/psm_bound_test.c`, in `make test`).

## Cost

Host counts (DERIVED: `psm_bound_test`, 2,016 camera poses over the walk, 3 pitches and 12 headings, routes A and B). No console times.

| Item | Open square | Closed, cut | Status |
|---|---|---|---|
| Drawn mesh, static triangles / vertices | 6,097 / 8,011 | 5,301 / 6,800 | DERIVED (bake counts) |
| With the 12 movers: model vertices / triangles | 9,051 / 6,617 | 7,840 / 5,821 | DERIVED |
| Caster triangles | 1,686 | 1,764 (the two gates) | DERIVED |
| Ground rings a frame | 97 | 46.1 mean, 67 at most | DERIVED |
| Ground points placed a frame | 5,400 mean | 1,943 mean, 3,608 at most | DERIVED |
| Ground cells sent a frame (2 triangles each) | 3,948 mean | 1,185 mean, 2,610 at most | DERIVED |
| Shadow texel on the ground ahead | 1 | 0.46 mean, 0.57 at most, never larger | DERIVED |
| Fog | none | the PVR's fog table: no cost a vertex | FACT (the PVR's table fog) |
| Frame time | | | NOT RUN |

The test also checks that every ground cell the full window sends that can touch the square is sent by the cut one, with the same screen positions, and that no new cell appears.

## Recommended limits

- Cut a closed place's ground at its walls. Status ADVISED: no console run yet. To prove it, run `turncost-t5-keep` against `turncost-t6-bound` and compare each stage's frame time and placement time.
- Fit the shadow map to the ground that can be seen, not to the view's far plane. Status ADVISED, with the same test.

## Pitfalls

- **Only for a closed place.** Any gap in the walls shows ground outside the bound, which is no longer drawn. Without `bound_ok`, the scene ignores `PSM_WORLD_BOUND`.
- **Fog distance.** Keep DRAW DISTANCE past the farthest thing anyone can see. A shorter one cuts the keep off.
- **The warp map** keeps the view's fit. The cut still shortens its ground.
- **A changed walk.** Change `WALK_CLOSED` in the bake and `PSM_TOWN_ZS0` in `psm_town.h` together. The bake's faces-nobody-sees test uses the walk.

## Two more switches for the same frame (step 4)

These are not part of the cut. They are in the same builds because they work on the same placement code.

- **Still camera, seen marks kept** (`PSM_PLACE_VIS` = 16, a `place_opt` bit). When the camera has not moved, the list of model pieces the view sees cannot change. So the placement keeps that list and tests only the moving pieces. It does this only when the piece count and the moving lists are the same as at the last full test. Host check: `demo/psm/test/psm_keep_test.c`, 0 of 240 steps differ from the full test, and the list was kept on 120. View cost stage option `VC_VIS` = 1024 (`build.py --vis`). NOT RUN on a console.
- **Cold code** (`PSM_COLD` = 0, a build flag; `build.py --cold`). The code that runs only at load or when the text changes is marked cold. The compiler then puts it away from the frame's code. The SH-4's instruction cache is 8 KB and direct mapped, so a big function sitting between two hot ones pushes them onto the same cache lines. This changes only where the code sits, not what it does. NOT RUN.
- **Route B's kept caster map** (`PSM_KEEP_CAST` = 2, a `keep_opt` bit). The square's map stands still, so the walls and towers are drawn into route B's shadow map only when the sun steps. A copy is kept. Each frame only the patches the people and hens covered last frame are copied back, and they are drawn again. Host check: 0 of 240 maps differ from drawing everything, about 1,360 texels copied back a frame of 65,536 (DERIVED). `build.py --cast`, A/B `turncost-t7-gv` against `turncost-t8-cast`. NOT RUN.
- **Route A's fast map pass** (`psm_send_map_fast`, `build.py --fast`, view cost option `VC_FAST` = 4096). The square's map is flat (no perspective), so a caster triangle inside it needs no cutting and no divide: its corners go straight to map pixels. And the corners are written straight into the SH-4's store queue, which hands them to the PVR. Host check: the same triangles in the same order as the plain pass over 1,080 poses; 1,638 of the 1,764 caster triangles a pose take the short way (DERIVED). A/B `turncost-t8-cast` against `turncost-t9-fast`. NOT RUN.
- **The screen's strips straight to the store queue** (`psm_sink_t.fast`, `build.py --sq`, view cost option `VC_SQ` = 8192). The ground and the models are sent the same way as the fast map pass: each corner written straight into the store queue, with no copy in RAM first. Host check: the same lists as the plain send over 1,080 poses (DERIVED). A/B `turncost-t9-fast` against `turncost-t10-sq`. NOT RUN.
- The A/B: `turncost-t6-bound` against `turncost-t7-gv` (the cut, the ground option 128 and `--vis`) and `turncost-t7-gvc` (the same and `--cold`). NOT RUN.

## A coarser ground (the ground size)

> **In plain words.** The square's floor is flat, but the demo cut it into about 4,600 small triangles at the first view. Most of that detail was there for things a flat floor does not need on route A. The ground size setting uses fewer, bigger pieces of the same pattern. The floor's stones and route A's shadows look the same, because both are pictures laid on the floor, and the Dreamcast lays a picture on a big triangle as exactly as on a small one. What gets coarser is anything worked out at the corners only: the soft darkening at the foot of the walls, and on route B the shadows themselves.

**Try this first**

1. Build the short run: `python -I demo/psm/turncost/build.py --tag <new tag> --short --elf-only`. It measures all four sizes in one program, on both routes. NOT RUN on a console.
2. To try a size in the walk-about program, build with `-DPSM_GROUND_CK_DEFAULT=4u -DPSM_GROUND_RK_DEFAULT=3.0f` (about 400 triangles at the first view). The default is 1u and 1.0f, the full ground. NOT RUN.

| Size | Rings x, spokes x | Triangles at the first view | Status |
|---|---|---|---|
| Full | 1, 1 | 4,612 | DERIVED (host count) |
| 23 | 1, 2 | 2,386 | DERIVED |
| 12 | 2, 2 | 1,226 | DERIVED |
| 4 | 3, 4 | 424 | DERIVED |

What looks different (DERIVED from the maths, not seen on a television yet):

- **Route A:** the paving and the sun's shadows are the same. The darkening at the foot of the walls is wider and softer, and at the coarsest size it can come and go as the camera moves.
- **Route B:** shadow edges become wide, soft ramps. A walker's or a hen's shadow can fall between two corners and vanish. The fix is built (next section): route B's ground gets its shadow as a picture too, the way route A does.

Host check: `demo/psm/test/psm_gsize_test.c` (in `make test`). At every size, no floor point seen inside the walls is left uncovered, no corner leaves the pattern, and route A's shadow coordinates match the map at the middle of each piece.

## Route B's ground shadow as a picture, and kept colours (t12)

> **In plain words.** Route B works its shadows out on the main processor (the SH-4) and, until now, only at the floor's corners. With a coarse floor, small shadows slipped between corners. Now the SH-4 paints the floor's shadow into a small picture, one dot for each dot of its shadow map, and the Dreamcast lays that picture on the floor the way route A does. While the sun stands still, only the patches round the people and hens are painted again each frame. And when the camera stands still too, the floor's and the buildings' colours are not worked out again: last frame's are kept.

**Try this first**

1. The short run has both on: `python -I demo/psm/turncost/build.py --tag <new tag> --short --elf-only`. Its fifth page, SHADOW PARTS, shows how long route B's map keeping and the picture took. NOT RUN on a console.
2. In the walk-about program: build with `-DPSM_GTEX_DEFAULT=1u` (route B's picture, `PSM_GTEX_B` 1) and add `PSM_KEEP_COLOUR` (4) to the keep bits. The picture needs the kept caster map (`PSM_KEEP_CAST`, 2) and the small world. NOT RUN.

| Setting | Value | What it does | Status |
|---|---|---|---|
| `PSM_GTEX_B` | 1 | Route B's floor shadow as a picture, 256 KB of video memory at map size 256 | DERIVED (host test), NOT RUN |
| `PSM_KEEP_COLOUR` | 4 | Keep the floor's and still buildings' colours on a still camera | DERIVED (host test), NOT RUN |

Host check (`demo/psm/test/psm_gtex_test.c`, in `make test`, DERIVED): over 240 route B steps the picture painted patch by patch matches one painted whole, and it agrees with the old corner check at all 184,468 floor corners tested. About 14 % of the picture is painted again a step.

## A sun that stands still, and route B's model checks kept (t13)

> **In plain words.** The town's sun no longer moves: the owner fixed it at build time, at the boot view's two in the afternoon, and there is no time of day any more. So everything that depends on the sun alone is worked out on the first frame and kept: the shadow map's place, the still buildings' shadow and their colours. On route B, the buildings' corners are checked against the shadow map once; after that only the corners near a person or a hen are checked again, and only the ones whose shadow changed get a new colour. A new results page shows each stage's slowest frame and what happened on it. Keep lights still; if a moving light is truly needed, ask the owner first ([static lights](static-lights.md)).

**Try this first**

1. The short run has all of it: `python -I demo/psm/turncost/build.py --tag <new tag> --short --elf-only`. Its sixth page, WORST FRAMES, gives each stage's slowest frame, where it fell, and its letters (H the readout's wait, K route B's map drawn again, G route B's picture painted whole, R route B's buildings all checked, S the sun moved, C the colours worked out again, P everything placed again). NOT RUN on a console.
2. To see the old moving sun, build with `-DPSM_SUN_FIXED=0`. To put the fixed sun elsewhere: `-DPSM_SUN_AZ=<degrees> -DPSM_SUN_EL=<degrees>` (both).

| Setting | Value | What it does | Status |
|---|---|---|---|
| `PSM_SUN_FIXED` | 1 | The town's sun fixed at build time; the clock and the sun's rows do nothing | DERIVED (host tests), NOT RUN |
| `PSM_SUN_HOUR` | 14.0 | The time of day the fixed sun is worked out from | DERIVED, NOT RUN |
| `PSM_KEEP_RECV` | 8 | Route B: check the buildings' corners once, then only those near the movers | DERIVED (host test), NOT RUN |

Host check (`demo/psm/test/psm_gtex_test.c`, DERIVED): over 240 route B steps with the people moving 3 seconds on a step in turns of 40, 484 to 556 building corners are checked again a step against 3,857 seen ones checked before, 18 to 24 change, the colours are kept on 235 steps, and 0 steps differ from checking everything. The kept map place (`psm_bound_test.c`): 0 of 240 steps differ.

## The cache layout, the spheres, the raster split and the ground colour (t14)

> **In plain words.** The SH-4 keeps a small copy of recent memory (16 KB) and decides where a piece goes from its address alone. When two lists the frame reads side by side start at the same place in that copy, they keep pushing each other out. Tanaka-san found several such pairs in the program. t14 moves them apart with gaps ("pads") and starts the big blocks of memory on a 16 KB boundary so the places are known. It also tries four other speed-ups, each on its own switch so the console can say which one helps: testing the hidden parts of the ground as balls in one batch, a short path for shadow triangles that need no cutting, writing the ground's colours a whole line at a time, and checking the ground against the shadow map with one sum a point (the sun's map is the same everywhere, so the division and the square root each point took are done once).

**Try this first**

1. Everything: `python -I demo/psm/turncost/build.py --tag <new tag> --short --t14-all --elf-only`. The first page has a t14 line that says which parts are in the build. NOT RUN on a console.
2. One at a time, for an A/B: `--t14` (the pads and the 16 KB start), `--sphere`, `--split`, `--cground`.
3. The one-sum shadow check: `--no-gtex --uniform` against `--no-gtex` alone. It only works where route B checks the ground point by point, and the short run's ground picture (on by default in `--short`) does that check another way, so `--no-gtex` turns the picture off in both builds. NOT RUN on a console.

| Setting | Value | What it does | Status |
|---|---|---|---|
| `PSM_ALIGN_16K` | 1 with `--t14` (0 by default) | The frame, the scene and the occlusion start on 16 KB | DERIVED (ELF read), NOT RUN |
| `PSM_PAD_MV`, `PSM_PAD_MN`, `PSM_PAD_MKIND`, `PSM_PAD_MT`, `PSM_PAD_MSCR`, `PSM_PAD_MCOL`, `PSM_PAD_LUT` | 2720, 4096, 4096, 2048, 4096, 2048, 256 with `--t14` (0 by default) | The gaps between the arrays that shared a place | DERIVED (ELF read), NOT RUN |
| `PSM_PLACE_SPHERE` | 32 (`--sphere`) | The hidden-ground and model blocks tested as balls in one batch | DERIVED (host test), NOT RUN |
| `SH4DER_PSM_RASTER_SPLIT` | 1 (`--split`) | Route B's shadow triangles: a short path when no cut is needed | DERIVED (host test), NOT RUN |
| `PSM_COLOUR_GROUND` | 4 (`--cground`) | The ground's colours a whole cache line at a time ([colour](../effects/colour.md)) | DERIVED (host test), NOT RUN |
| `SH4DER_PSM_RASTER_UNIFORM` | 1 (`--uniform`, with `--no-gtex`; 0 by default) | Route B's ground checked against the sun's map with one sum a point | DERIVED (host test), NOT RUN |

Host checks (DERIVED): the same picture to the pixel with the balls over 432 views (`psm_place_cmp.c`), which place 4,312 ground points at the boot view against the boxes' 4,078; the same shadow map from 20,000 triangles with the short path (`test/psm_raster_split_test.c`); the same ground colours (`psm_colour_test.c`); the same shadow bytes with the one-sum check over 8,000 points (`test/psm_raster_uniform_test.c`). How many points it would touch (host count, short run, route B, DERIVED): with the ground picture off, 3,094 ground points a frame still and 1,900 turning at the full ground, 333 and 221 at the coarsest; with the picture on, none. The models' checks (about 450 to 570 kept points round the movers and 210 to 1,000 points on the movers a frame) are not changed by it. Where each array now starts is in the README's t14 table.

## Open

- The t14 switches on a console, each on and off (the short run): NOT RUN.
- The one-sum check for the models too (they are checked a point at a time, about 700 to 1,600 a frame in the short run): not written.
- The static sun, route B's kept checks and the worst frames page on a console (the short run, t13): NOT RUN.
- Route B's picture and the kept colours on a console (the short run, t12): NOT RUN.
- The frame and placement times on a console (A/B above): NOT RUN.
- The ground sizes' frame times, and how each looks on a television (the short run, vc-h): NOT RUN.
- Whether the far walls' fog looks right on a television. The owner's eye decides.

## Related

- [Off-screen skip [viewcull]](../effects/viewcull.md), [Sun shadow map [psm]](../effects/psm.md), [Tools and safety guide](../start-here/genre-tools-and-safety.md), [What do you want to make?](../start-here/what-do-you-want.md)
