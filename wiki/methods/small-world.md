---
title: "Small world [world bound]: draw only what is inside the walls"
tags: [method, psm, ground, camera]
updated: 2026-12-06
sources: [demo/psm/psm_scene.h (PSM_WORLD_BOUND, psm_bound_rows_, psm_bound_cells_), demo/psm/tools/bake_square.py (--closed), demo/psm/psm_town.h (PSM_TOWN_CLOSED), demo/psm/psm_dc.c (PSM_WORLD_DEFAULT), demo/psm/psm_viewcost.h, demo/psm/test/psm_bound_test.c, demo/psm/turncost/build.py, Makefile (SQUARE=closed), wiki/reference.md "The shadow demo's small world (the closed square)", wiki/reference.md "The shadow demo's ground size"]
---
# Small world [world bound]: draw only what is inside the walls

**What you will learn:** how to cut a walled place's ground, shadow map and mesh down to what the player can see, and the switches that go with it in the shadow demo (the Dreamcast program in `demo/psm/` that draws one scene's sun shadows two ways).
**For:** a programmer whose level is a closed place (a courtyard, an arena, a room, a walled town) and whose ground or terrain reaches far past what the player can see.

> **In plain words.** The shadow demo's square has walls 6 m high, and the camera is 1.7 m off the ground. Nobody standing inside can see ground outside the walls. With the cut switched off (the normal square, with its two gaps open), the demo lays out ground to 92 m in every direction and sizes its shadow map (the sun's picture of the scene) to cover everything the camera could see out to 70 m. The small world shuts the square's two gaps with gates and stops the ground at the walls. The shadow map then covers only the square, so the same map gives finer shadows. A little fog softens the far walls. Inside the walls the picture is the same.

## Words used on this page

- **The cut:** the switch `PSM_WORLD_BOUND` that stops the ground, the shadow map and the drawn mesh at the walls.
- **The bound:** the walls' outer faces, which mark the edge of what anyone can see.
- **Route A and route B:** the two ways the shadow demo makes its sun shadow map. In route A the graphics chip (PVR) draws the map. In route B the main processor (SH-4) draws it and compares depths. See [Shadow map routes](../shadows/psm-routes.md).
- **Uniform map and warp map:** the uniform map gives every texel the same size of ground. The warp (perspective) map stretches texels to give more detail near the camera.
- **Casters and movers:** casters are the objects that cast shadows. Movers are the casters that move, such as the people and the hens (small chicken figures in the square).
- **The kept caster map:** a copy of the shadow map that holds only the casters that never move, so it is not drawn again each frame.

## What it looks like

- The north gate and the south street are shut by wooden gates 4.5 m high. There is no view down the street.
- A light fog on the far walls and on the keep (a tower in the square). Nearby things have none.
- Sharper ground shadows. The map covers about 28 x 31 m, instead of all the ground the camera can see.
- The ground, its baked occlusion and its colours inside the walls are unchanged.

## How to turn it on

1. Build the small world: `make psm-dc SQUARE=closed` (the bake is `bake_square.py --closed`). For the view cost test, a fixed script of camera views that times where each frame's time goes, build with `python -I demo/psm/turncost/build.py --tag <your tag> --ship --keep --bound --elf-only`. The `--tag` is a name you pick for this build's files. `--ship` turns on the settings the town ships with, in every stage of the test. `--keep` keeps the tables that depend on the sun alone. `--bound` turns on the cut. `--elf-only` stops after the program file is built, so no disc image is made.
2. Turn the cut on with `-DPSM_WORLD_DEFAULT=1u`. (`PSM_WORLD_BOUND` = 1 is the bit that turns the cut on in the program's world-size flags, `psm_frame_t.world_opt`. The default in `demo/psm/psm_dc.c` is 0, except for the playable town, the walkable version of the square, which starts with it on.) In the view cost test the same switch is the option `VC_BOUND` 512, which is added to every stage (each stage is one of the test's scripted views).
3. Keep the fog that comes with it: `PSM_BOUND_DIST_I` 10, which sets DRAW DISTANCE `psm_dist_m[10]` = 75 m with the fog rising from 32 m. The farthest thing anyone can see, the top of the keep, is 64 m from the walk (the area the camera can walk about in) and stays in view.

| Setting | Value | What it does |
|---|---|---|
| `SQUARE=closed` | make option | Builds the small world (the bake runs `bake_square.py --closed`) |
| `PSM_WORLD_DEFAULT` | `-DPSM_WORLD_DEFAULT=1u` | Starts the program with the cut on (`PSM_WORLD_BOUND` = 1 is that bit) |
| `VC_BOUND` | 512 | The same switch as a stage option in the view cost test |
| `PSM_BOUND_DIST_I` | 10 | Draw distance 75 m, with the fog rising from 32 m |

The cut only acts on a scene that is closed all round. The closed square sets the scene's `bound_ok` flag when its header gives the walls' outer edges (`PSM_TOWN_BOUND_X0` and the others). Without that flag the scene ignores `PSM_WORLD_BOUND`.

## What it does

**The closed bake** (`bake_square.py --closed`, `SQUARE=closed`):

- **Gates.** A door is set in each gap, in the opening's own sides (the reveal, the short walls that line the hole). It is also a shadow caster, so the sun does not shine through a shut gate.
- **Routes.** The walk (the area the camera can move in) ends inside the south wall, at story z -15.5. Story coordinates are metres from the square's centre, with z running north, so this point is 15.5 m south of the centre. The porter (one of the eight people who walk the square) comes in at the north gate and leaves at the south gate. The bake reads the walking routes from `psm_town.h`, from the list after the marker for its build: `PSM_TOWN_CLOSED_ROUTES` for the closed square, `PSM_TOWN_OPEN_ROUTES` for the open one. Keep both lists in the file.
- **Faces nobody sees** are left out of the drawn mesh:
  - Tops above the eye on solid pieces (walls, towers, gate towers, buttresses, the colonnade slab). Their own body hides them from below.
  - Faces of solid pieces that turn away from every eye position in the walk.
  - Parts outside the walls that sit under every line of sight over them. The test uses the lowest wall top, 4.5 m. That is the top of the gates' lintels (the beams over each gap), the lowest part of the wall.
  - The first two rules apply only to faces whose outward side the bake recorded (the side that faces away from the solid the face belongs to). The other faces are not checked by those two rules. Culling (the chip skipping faces that turn away from the eye) is off in this demo, so the order of a triangle's corners says nothing about which side is seen.
- **Casters.** All of them stay. The keep and the corner towers shade the square from outside it.
- **The header** says what can be seen: `PSM_TOWN_BOUND_X0` to `PSM_TOWN_BOUND_ZS1`, the walls' outer faces.

**The cut** (`PSM_WORLD_BOUND`, `psm_frame_t.world_opt`), which stops everything at the bound:

- **Rings.** The ground is rings round the camera. They end where the farthest edge of the camera's view leaves the bound, instead of at `PSM_ROW_END` (92 m, where the rings end without the cut).
- **Cells.** A cell (the square of ground between four neighbouring points) whose box misses the bound is never placed (put on the list of things to draw this frame) or sent. A ground point that no cell still in use touches is not placed, gets no route A map coordinates (the place in route A's shadow map that the point reads), and is not compared against the route B map (the shadow check that route B makes for each point).
- **Near the camera** the rings stay 0.25 m deep. The ground points sit on one fixed grid and move only in whole steps, so a route B shadow edge does not shimmer as the camera moves.
- **Shadow map.** The uniform map is sized and placed (fitted) to the eight corners of the box the walls make, over the slab. The slab is the band of heights the map must cover: `PSM_TOWN_SLAB_A` (0.5 m) for route A, which covers the ground only, and `PSM_TOWN_SLAB_B` (13 m) for route B, which covers the ground and the walls. The map is not fitted to the view out to `PSM_FAR` (70 m). It does not move while the camera turns. The perspective (warp) map keeps the fit to the view, because the points it samples must lie inside the view.

## Settings

| Setting | Value | What it does |
|---|---|---|
| `PSM_WORLD_BOUND` | 1 | The cut: rings, cells and map fit end at the walls |
| `PSM_WORLD_DEFAULT` | 0, except the playable town, which starts at 1 | The program's start state; 1 starts with the cut on |
| `PSM_BOUND_DIST_I` | 10 | Draw distance index, 75 m, with fog from 32 m |
| `PSM_TOWN_SLAB_A` / `_B` | 0.5 m / 13 m | The height band the map covers (the slab): the ground for route A, the ground and the walls for route B |

## Pitfalls

- **Only for a closed place.** Any gap in the walls shows ground outside the bound, which is no longer drawn.
- **Fog distance.** Keep DRAW DISTANCE past the farthest thing anyone can see. A shorter one cuts the keep off.
- **The warp map** keeps the view's fit. The cut still shortens its ground.
- **A changed walk.** Change `WALK_CLOSED` in the bake and `PSM_TOWN_ZS0` in `psm_town.h` together. The bake leaves out faces that nobody can see from the walk, so it needs the walk too.
- The bake fails when a walking route of the people (the cast) or the fenced hen pen runs through a solid footprint (the ground a solid piece stands on).

## More switches for the same frame

These are not part of the cut. They work on the same placement code (the code that decides which ground points and model pieces are placed on screen each frame).

| Setting | Value | What it does |
|---|---|---|
| `PSM_PLACE_VIS` | 16 (a `place_opt` bit; `VC_VIS` 1024, `build.py --vis`) | Still camera, seen marks kept. A seen mark is a mark on each model vertex that the view sends. When the camera has not moved, those marks cannot change, so the placement keeps them and makes them again only for the moving pieces. It does this only when no whole placement has been made since the last full test, and the model's vertex and triangle counts are the same as then |
| `PSM_COLD` | build flag, 0 by default (`build.py --cold`) | Code that runs only at load, or only when the on-screen text changes (the lines of text and the result pages), is marked cold, so the compiler puts it away from the frame's code. The SH-4's instruction cache is 8 KB and direct mapped, so a big function between two hot ones can push them onto the same cache lines. This changes only where code sits |
| `PSM_KEEP_CAST` | 2 (`build.py --cast`) | Route B's kept caster map. See [static lights](static-lights.md) |
| `psm_send_map_fast`, `PSM_MAP_FAST_DEFAULT` | `VC_FAST` 4096, `build.py --fast` | Route A's fast map pass. The square's map is flat, so a caster triangle inside it needs no cutting (trimming it where it crosses an edge of the map) and no divide (the division by depth that turns a 3D point into a point on the picture): its corners go straight to map pixels and are written straight into the SH-4's store queue (the fast path to the graphics chip) |
| `psm_sink_t.fast`, `PSM_RS_FAST_DEFAULT` | `VC_SQ` 8192, `build.py --sq` | The screen's strips go straight to the store queue. The ground and models are sent the same way as the fast map pass |

## A coarser ground (the ground size)

> **In plain words.** The square's floor is flat, but the demo cuts it into a great many small triangles from the view the program starts with (the table below counts them). Most of that detail is not needed on route A. The ground size setting uses fewer, bigger pieces of the same pattern. The floor's stones and route A's shadows look the same, because both are pictures laid on the floor, and the Dreamcast lays a picture on a big triangle as exactly as on a small one. What gets coarser is anything worked out at the corners only: the soft darkening at the foot of the walls, and on route B the shadows themselves.

The ground is laid out as rings round the camera with spokes running out from it. Set the size with these two settings, for example `-DPSM_GROUND_CK_DEFAULT=4u -DPSM_GROUND_RK_DEFAULT=3.0f`. The short view cost run (`build.py --short`, a shorter view cost test) runs all four sizes in one program.

| Setting | Value | What it does |
|---|---|---|
| `PSM_GROUND_CK_DEFAULT` | 1 (full) | Use every ck-th spoke (the lines that run out from the camera across the ground; 1 uses every one) |
| `PSM_GROUND_RK_DEFAULT` | 1.0 (full) | The step between the rings |

| Size | ck (every ck-th spoke) | rk (rings step) | Triangles at the starting view |
|---|---|---|---|
| Full | 1 | 1 | 4,612 |
| Half spokes | 2 | 1 | 2,386 |
| Coarser | 2 | 2 | 1,226 |
| Coarsest | 4 | 3 | 424 |

What looks different:

- **Route A:** the paving and the sun's shadows are the same. The darkening at the foot of the walls is wider and softer, and at the coarsest size it can come and go as the camera moves.
- **Route B:** shadow edges become wide, soft ramps, and a walker's or hen's shadow can fall between two corners and vanish. The fix is the next section: route B's ground gets its shadow as a picture too.

## Route B's ground shadow as a picture, and kept colours

> **In plain words.** Route B works its shadows out on the main processor and, by default, only at the floor's corners. With a coarse floor, small shadows slip between corners. With this on, the SH-4 paints the floor's shadow into a small picture, one dot for each dot of its shadow map, and the Dreamcast lays that picture on the floor the way route A does. While the sun stands still, only the small rectangles of the picture round the people and hens are painted again each frame. When the camera stands still too, the floor's and the buildings' colours are not worked out again: last frame's are kept.

| Setting | Value | What it does |
|---|---|---|
| `PSM_GTEX_B` | 1 | Route B's floor shadow as a picture, 256 KB of video memory at map size 256; build with `-DPSM_GTEX_DEFAULT=1u` |
| `PSM_KEEP_COLOUR` | 4 | Keep the floor's and still buildings' colours on a still camera |

The picture needs the kept caster map (`PSM_KEEP_CAST` 2), the bounded fit and the uniform map. `build.py --short` turns on both the picture and the kept colours in the view cost run. To build just those two, add what they need: `--bound --keep --cast --gtex --ckeep`. Here `--gtex` is the picture, `--ckeep` the kept colours, and `--keep` the sun's kept tables, which the kept colours need.

## A sun that stands still, and kept shadow checks for route B's models

The town's sun is fixed at build time (`PSM_SUN_FIXED` 1, from `PSM_SUN_HOUR` or `PSM_SUN_AZ` and `PSM_SUN_EL`), so everything that depends on the sun alone is worked out on the first frame and kept: the shadow map's place, the still buildings' shadow and their colours. On route B, the buildings' corners are checked against the shadow map once (each check asks whether that corner is in shadow); after that only the corners near a person or a hen are checked again (`PSM_KEEP_RECV` 8), and only the ones whose shadow changed get a new colour. To build with the moving sun, give `-DPSM_SUN_FIXED=0`. Keep lights still: [static lights](static-lights.md).

The view cost test ends with a WORST FRAMES page. For each stage (one of the test's scripted views), it lists the slowest frame, that frame's number within the stage, and a letter for each thing that happened on it:

| Letter | What happened on that frame |
|---|---|
| H | The on-screen text (the readout) waited for the graphics chip |
| K | Route B's map was drawn again |
| G | Route B's picture was painted whole |
| R | Route B's buildings were all checked |
| S | The sun moved |
| C | The colours were worked out again |
| P | Everything was placed again |

| Setting | Value | What it does |
|---|---|---|
| `PSM_SUN_FIXED` | 1 | The town's sun fixed at build time; the clock and the sun's lines in the settings panel do nothing |
| `PSM_SUN_HOUR` | 14:00 (the hour the program starts at; the default is `PSM_CLOCK_BOOT`, 14.0) | The time of day the fixed sun is worked out from |
| `PSM_KEEP_RECV` | 8 | Route B: check the buildings' corners once, then only those near the movers |

## Cache layout, spheres, raster split and ground colour

> **In plain words.** The SH-4 keeps a small copy of recent memory (16 KB). Each address can go into only one place in that copy, and the address alone decides which place. When two arrays (blocks of numbers) that the frame reads side by side start at the same place in that copy, they keep pushing each other out. These switches move such arrays apart with gaps ("pads") and start the big blocks of memory on a 16 KB boundary so the places are known. Four more switches, each on its own, so each can be compared with and without it.

The command below builds all four, and the uniform ground compare for route B as well: `python -I demo/psm/turncost/build.py --tag <your tag> --short --t14-all --no-gtex --uniform --elf-only`. `--t14-all` turns on four switches: the cache layout (`--t14`), the sphere cull (`--sphere`), the raster split (`--split`) and the ground colour (`--cground`). Each of the four can also be built alone.

| Setting | Value | What it does |
|---|---|---|
| `PSM_ALIGN_16K` | 1 with `--t14` (0 by default) | The frame, the scene and the occlusion start on 16 KB |
| `PSM_PAD_MV`, `PSM_PAD_MN`, `PSM_PAD_MKIND`, `PSM_PAD_MT`, `PSM_PAD_MSCR`, `PSM_PAD_MCOL`, `PSM_PAD_LUT` | 2720, 4096, 4096, 2048, 4096, 2048, 256 with `--t14` (0 by default) | The gaps between the arrays that shared a place |
| `PSM_PLACE_SPHERE` | 32 (`--sphere`) | The blocks of ground the view cannot see, and the model blocks, each tested as a sphere (a ball that wraps the block), all in one batch |
| `SH4DER_PSM_RASTER_SPLIT` | 1 (`--split`) | Route B's shadow triangles: a shorter drawing path for a triangle that lies wholly inside the map, which needs no cutting at the map's edge |
| `PSM_COLOUR_GROUND` | 4 (`--cground`) | The ground's colours a whole cache line at a time ([colour](../effects/colour.md)) |
| `SH4DER_PSM_RASTER_UNIFORM` | 1 (`--uniform`, with `--no-gtex`; 0 by default) | Route B's ground checked against the sun's map, each point with one sum of numbers and no divide |

The one-sum check (the row above) works only where route B checks each ground point one at a time. The ground picture (on by default in `--short`) does that check another way, so `--no-gtex` turns the picture off for it. Where each array starts is in the cache layout table in the repository's `README.md`.

## Related

- [Frustum Culling](../effects/viewcull.md), [Shadow Maps](../effects/psm.md), [Static lights](static-lights.md), [Tools and safety guide](../start-here/genre-tools-and-safety.md), [What do you want to make?](../start-here/what-do-you-want.md)
