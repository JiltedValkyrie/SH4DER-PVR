---
title: "Small world [world bound]: draw only what is inside the walls"
tags: [method, psm, ground, camera]
updated: 2026-12-06
sources: [demo/psm/psm_scene.h (PSM_WORLD_BOUND, psm_bound_rows_, psm_bound_cells_), demo/psm/tools/bake_square.py (--closed), demo/psm/psm_town.h (PSM_TOWN_CLOSED), demo/psm/psm_dc.c (PSM_WORLD_DEFAULT), demo/psm/psm_viewcost.h, demo/psm/test/psm_bound_test.c, demo/psm/turncost/build.py, Makefile (SQUARE=closed), README.md "The shadow demo's small world (the closed square)", README.md "The shadow demo's ground size"]
---
# Small world [world bound]: draw only what is inside the walls

**What you will learn:** how to cut a walled place's ground, shadow map and mesh down to what the player can see, and the switches that go with it in the shadow demo.
**For:** a programmer whose level is a closed place (a courtyard, an arena, a room, a walled town) and whose ground or terrain reaches far past what the player can see.

> **In plain words.** The shadow demo's square has walls 6 m high, and the camera is 1.7 m off the ground. Nobody standing inside can see ground outside the walls. The open demo lays out ground to 92 m in every direction and fits its shadow map to everything the camera could see out to 70 m. The small world shuts the square's two gaps with gates and stops the ground at the walls. The shadow map then covers only the square, so the same map gives finer shadows. A little fog softens the far walls. Inside the walls the picture is the same.

## What it looks like

- The north gate and the south street are shut by wooden gates 4.5 m high. There is no view down the street.
- A light fog on the far walls and on the keep. Nearby things have none.
- Sharper ground shadows. The map covers about 28 x 31 m instead of the view's ground.
- The ground, its baked occlusion and its colours inside the walls are unchanged.

## How to turn it on

1. Build the small world: `make ... SQUARE=closed` (the bake is `bake_square.py --closed`). For the view cost test: `python -I demo/psm/turncost/build.py --tag <your tag> --ship --keep --bound --elf-only`.
2. Turn the cut on with `-DPSM_WORLD_DEFAULT=1u` (`PSM_WORLD_BOUND` = 1 is that bit; the default in `demo/psm/psm_dc.c` is 0, except the playable town, which starts with it on). In the view cost test it is the stage option `VC_BOUND` 512.
3. Keep the fog that comes with it: `PSM_BOUND_DIST_I` 10, which sets DRAW DISTANCE `psm_dist_m[10]` = 75 m with the fog rising from 32 m. The farthest thing anyone can see, the keep's top, is 64 m from the walk and stays in view.

The cut only acts on a scene that says it is bounded (`bound_ok`). Without it the scene ignores `PSM_WORLD_BOUND`.

## What it does

**The closed bake** (`bake_square.py --closed`, `SQUARE=closed`):

- **Gates.** A door is set in each gap's reveal. It is also a shadow caster, so the sun does not shine through a shut gate.
- **Routes.** The walk ends inside the south wall (story z -15.5). The porter comes in at the north gate and leaves at the south gate (`psm_town.h` under `PSM_TOWN_CLOSED`; keep both `PSM_TOWN_CLOSED_ROUTES` and `PSM_TOWN_OPEN_ROUTES`, the bake reads them).
- **Faces nobody sees** are left out of the drawn mesh:
  - Tops above the eye on solid pieces (walls, towers, gate towers, buttresses, the colonnade slab). Their own body hides them from below.
  - Faces of solid pieces that turn away from every eye position in the walk.
  - Parts outside the walls that sit under every line of sight over them. The test uses the lowest wall top, 4.5 m.
  - The first two rules apply only to faces whose outward side was given in the bake. Culling is off in this demo, so the order of a triangle's corners says nothing about which side is seen.
- **Casters.** All of them stay. The keep and the corner towers shade the square from outside it.
- **The header** says what can be seen: `PSM_TOWN_BOUND_X0` to `PSM_TOWN_BOUND_ZS1`, the walls' outer faces.

**The cut** (`PSM_WORLD_BOUND`, `psm_frame_t.world_opt`):

- **Rings.** The ground is rings round the camera. They end where the window's farthest ray leaves the bound, instead of at `PSM_ROW_END` (92 m).
- **Cells.** A cell that cannot touch the bound is never placed or sent. A ground point that no kept cell uses is not placed, gets no route A map coordinates, and is not compared against the route B map.
- **Near the camera** the 0.25 m rings are kept. It is the same lattice, so a route B shadow edge does not crawl.
- **Shadow map.** The uniform map is fitted to the bound's eight corners over the route's slab (`PSM_TOWN_SLAB_A` 0.5 m, `PSM_TOWN_SLAB_B` 13 m), not to the view out to `PSM_FAR` (70 m). It does not move while the camera turns. The perspective (warp) map keeps the view's fit, because its points must be in the view.

## Settings

| Setting | Value | What it does |
|---|---|---|
| `PSM_WORLD_BOUND` | 1 | The cut: rings, cells and map fit end at the walls |
| `PSM_WORLD_DEFAULT` | 0, except the playable town, which starts at 1 | The program's start state; 1 starts with the cut on |
| `PSM_BOUND_DIST_I` | 10 | Draw distance index, 75 m, with fog from 32 m |
| `PSM_TOWN_SLAB_A` / `_B` | 0.5 m / 13 m | The height slab the map is fitted over |

## Pitfalls

- **Only for a closed place.** Any gap in the walls shows ground outside the bound, which is no longer drawn.
- **Fog distance.** Keep DRAW DISTANCE past the farthest thing anyone can see. A shorter one cuts the keep off.
- **The warp map** keeps the view's fit. The cut still shortens its ground.
- **A changed walk.** Change `WALK_CLOSED` in the bake and `PSM_TOWN_ZS0` in `psm_town.h` together. The bake's faces-nobody-sees test uses the walk.
- The bake fails when a route of the cast or the hens' pen runs through a solid footprint.

## More switches for the same frame

These are not part of the cut. They work on the same placement code.

- **Still camera, seen marks kept** (`PSM_PLACE_VIS` 16, a `place_opt` bit; view cost option `VC_VIS` 1024, `build.py --vis`). When the camera has not moved, the list of model pieces the view sees cannot change. The placement keeps that list and tests only the moving pieces, only when the piece count and the moving lists are the same as at the last full test.
- **Cold code** (`PSM_COLD`, a build flag, 0 by default; `build.py --cold`). The code that runs only at load or when the text changes is marked cold, so the compiler puts it away from the frame's code. The SH-4's instruction cache is 8 KB and direct mapped, so a big function between two hot ones can push them onto the same cache lines. This changes only where code sits.
- **Route B's kept caster map** (`PSM_KEEP_CAST` 2; `build.py --cast`). See [static lights](static-lights.md).
- **Route A's fast map pass** (`psm_send_map_fast`, `PSM_MAP_FAST_DEFAULT`, `build.py --fast`, view cost option `VC_FAST` 4096). The square's map is flat, so a caster triangle inside it needs no cutting and no divide: its corners go straight to map pixels and are written straight into the SH-4's store queue.
- **The screen's strips straight to the store queue** (`psm_sink_t.fast`, `PSM_RS_FAST_DEFAULT`, `build.py --sq`, view cost option `VC_SQ` 8192). The ground and models are sent the same way as the fast map pass.

## A coarser ground (the ground size)

> **In plain words.** The square's floor is flat, but the demo cuts it into about 4,600 small triangles at the first view. Most of that detail is not needed on route A. The ground size setting uses fewer, bigger pieces of the same pattern. The floor's stones and route A's shadows look the same, because both are pictures laid on the floor, and the Dreamcast lays a picture on a big triangle as exactly as on a small one. What gets coarser is anything worked out at the corners only: the soft darkening at the foot of the walls, and on route B the shadows themselves.

Set it with `PSM_GROUND_CK_DEFAULT` (every ck-th spoke) and `PSM_GROUND_RK_DEFAULT` (the rings' step), for example `-DPSM_GROUND_CK_DEFAULT=4u -DPSM_GROUND_RK_DEFAULT=3.0f`. The short view cost run (`build.py --short`) runs all four sizes in one program.

| Size | ck (every ck-th spoke) | rk (rings step) | Triangles at the first view |
|---|---|---|---|
| Full | 1 | 1 | 4,612 |
| Half spokes | 2 | 1 | 2,386 |
| Coarser | 2 | 2 | 1,226 |
| Coarsest | 4 | 3 | 424 |

What looks different:

- **Route A:** the paving and the sun's shadows are the same. The darkening at the foot of the walls is wider and softer, and at the coarsest size it can come and go as the camera moves.
- **Route B:** shadow edges become wide, soft ramps, and a walker's or hen's shadow can fall between two corners and vanish. The fix is the next section: route B's ground gets its shadow as a picture too.

## Route B's ground shadow as a picture, and kept colours

> **In plain words.** Route B works its shadows out on the main processor and, by default, only at the floor's corners. With a coarse floor, small shadows slip between corners. With this on, the SH-4 paints the floor's shadow into a small picture, one dot for each dot of its shadow map, and the Dreamcast lays that picture on the floor the way route A does. While the sun stands still, only the patches round the people and hens are painted again each frame. When the camera stands still too, the floor's and the buildings' colours are not worked out again: last frame's are kept.

| Setting | Value | What it does |
|---|---|---|
| `PSM_GTEX_B` | 1 | Route B's floor shadow as a picture, 256 KB of video memory at map size 256; build with `-DPSM_GTEX_DEFAULT=1u` |
| `PSM_KEEP_COLOUR` | 4 | Keep the floor's and still buildings' colours on a still camera |

The picture needs the kept caster map (`PSM_KEEP_CAST` 2), the bounded fit and the uniform map. `build.py --short` turns both on in the view cost run. For the two alone, add the prerequisites: `--bound --keep --cast --gtex --ckeep`.

## A sun that stands still, and route B's model checks kept

The town's sun is fixed at build time (`PSM_SUN_FIXED` 1, from `PSM_SUN_HOUR` or `PSM_SUN_AZ` and `PSM_SUN_EL`), so everything that depends on the sun alone is worked out on the first frame and kept: the shadow map's place, the still buildings' shadow and their colours. On route B, the buildings' corners are checked against the shadow map once; after that only the corners near a person or a hen are checked again (`PSM_KEEP_RECV` 8), and only the ones whose shadow changed get a new colour. To build with the old moving sun, give `-DPSM_SUN_FIXED=0`. Keep lights still: [static lights](static-lights.md).

The view cost run's WORST FRAMES page lists each stage's slowest frame, where it fell, and a letter for each thing that happened on it: H the readout's wait, K route B's map drawn again, G route B's picture painted whole, R route B's buildings all checked, S the sun moved, C the colours worked out again, P everything placed again.

| Setting | Value | What it does |
|---|---|---|
| `PSM_SUN_FIXED` | 1 | The town's sun fixed at build time; the clock and the sun's rows do nothing |
| `PSM_SUN_HOUR` | the boot hour (14:00) | The time of day the fixed sun is worked out from |
| `PSM_KEEP_RECV` | 8 | Route B: check the buildings' corners once, then only those near the movers |

## Cache layout, spheres, raster split and ground colour

> **In plain words.** The SH-4 keeps a small copy of recent memory (16 KB) and decides where a piece goes from its address alone. When two lists the frame reads side by side start at the same place in that copy, they keep pushing each other out. These switches move such lists apart with gaps ("pads") and start the big blocks of memory on a 16 KB boundary so the places are known. Four more switches, each on its own, so each can be compared with and without it.

Build the lot with `python -I demo/psm/turncost/build.py --tag <your tag> --short --t14-all --no-gtex --uniform --elf-only`, or one at a time with `--t14`, `--sphere`, `--split`, `--cground`.

| Setting | Value | What it does |
|---|---|---|
| `PSM_ALIGN_16K` | 1 with `--t14` (0 by default) | The frame, the scene and the occlusion start on 16 KB |
| `PSM_PAD_MV`, `PSM_PAD_MN`, `PSM_PAD_MKIND`, `PSM_PAD_MT`, `PSM_PAD_MSCR`, `PSM_PAD_MCOL`, `PSM_PAD_LUT` | 2720, 4096, 4096, 2048, 4096, 2048, 256 with `--t14` (0 by default) | The gaps between the arrays that shared a place |
| `PSM_PLACE_SPHERE` | 32 (`--sphere`) | The hidden-ground and model blocks tested as balls in one batch |
| `SH4DER_PSM_RASTER_SPLIT` | 1 (`--split`) | Route B's shadow triangles: a short path when no cut is needed |
| `PSM_COLOUR_GROUND` | 4 (`--cground`) | The ground's colours a whole cache line at a time ([colour](../effects/colour.md)) |
| `SH4DER_PSM_RASTER_UNIFORM` | 1 (`--uniform`, with `--no-gtex`; 0 by default) | Route B's ground checked against the sun's map with one sum a point |

The one-sum check only works where route B checks the ground point by point. The ground picture (on by default in `--short`) does that check another way, so `--no-gtex` turns the picture off for it. Where each array starts is in the README's cache layout table.

## Related

- [Off-screen skip [viewcull]](../effects/viewcull.md), [Sun shadow map [psm]](../effects/psm.md), [Static lights](static-lights.md), [Tools and safety guide](../start-here/genre-tools-and-safety.md), [What do you want to make?](../start-here/what-do-you-want.md)
