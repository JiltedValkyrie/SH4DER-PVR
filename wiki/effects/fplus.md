---
title: "Tiled point lights [fplus]: many small lights, four at a time on each part of the screen"
tags: [effect, fplus, light, routine, design]
updated: 2026-12-02
sources: [third_party/kosmaths/include/kosmaths/ksma_light.h, third_party/kosmaths/include/kosmaths/ksma_normal.h, third_party/kosmaths/include/kosmaths/ksma_planes.h, include/sh4der_viewcull.h, include/sh4der_torch.h]
---
# Tiled point lights [fplus]: many small lights, four at a time on each part of the screen

**What you will learn:** how a dark level can hold a dozen or more small lights (lamps, a torch, gunfire) when each vertex is lit by at most four, and how the screen is cut into tiles so each part of it knows its four.
**For:** a programmer making a dark first-person shooter, or any dark scene with many small lights.

> **In plain words.** Lighting a vertex by every lamp in the level costs too much. So each frame we ask, for every 32 x 32 pixel square of the screen, which lamps can reach anything in that square, and keep the four that matter most. A vertex is then lit only by its square's four lamps. Lamps that never move can be worked out once, per room, when the level loads. The torch, a gun's flash and one more moving light per room join the same lists each frame.

This is a design. No header and no code exist yet: `fplus` is the plan for one.

## Try this first

Nothing to try yet. When the header lands, the first settings will be these, all NOT RUN and to be proved on a console:

1. A light list of `SH4DER_FPLUS_LIGHTS` 16 lights: position, radius, colour, STATIC or MOVING.
2. At most `SH4DER_FPLUS_PER_TILE` 4 lights a tile, on the screen's 20 x 15 grid of 32 x 32 pixel tiles (640 x 480).
3. Static lights baked into room cell lists at load; the torch, a weapon flash (`SH4DER_FPLUS_FLASH_FRAMES` 2, ADVISED) and one moving light a room added each frame.
4. Shade a vertex by its tile's (or its cell's) four lights; the result goes into the vertex colour.

**NOT RUN on a console. No header yet.** Guides: [Light and glow](../start-here/genre-light-and-glow.md), [what do you want](../start-here/what-do-you-want.md).

## STATIC LIGHT

The library's rule is static lights (see [static lights](../methods/static-lights.md)): a light's place is fixed at build time. fplus keeps that rule for every lamp in the level: they are baked into room cell lists at load and never culled again.

The client's choice, for the dark shooter this was designed for (the game's owner allowed it): three kinds of moving light, and no more.
- the torch the player holds,
- the flash of weapon fire,
- one other moving light in each room (a swinging lamp, a burning barrel carried, a passing vehicle).

Only those go through the per-frame tile cull. A client that wants more moving lights asks the owner first.

## The design

### 1. The light list

One array of `SH4DER_FPLUS_LIGHTS` (16, proposed) lights:

| Field | Meaning |
|---|---|
| `p[3]` | position, world units |
| `r` | radius: the light reaches exactly nothing at `r` |
| `rgb[3]` | colour, 0 .. 1 a channel, the brightness folded in |
| `flags` | `SH4DER_FPLUS_STATIC` or `SH4DER_FPLUS_MOVING` (one of the two) |

16 is the most a 4-bit index holds, so a tile's list of four is one 16-bit word. Why 16: the moving lights in a room are three (torch, flash, one other), and a view sees a few rooms' lamps; more than 16 lights touching one view is a level design question, not a lighting one. Raising it to 32 means a byte an index (32 bits a tile). Every light has a sphere: its centre `p` and its radius `r`.

Falloff (proposed): `a = (1 - d²/r²)²`, 0 at `r`, made from the squared distance alone, so no square root for the falloff. Lambert's term needs the unit direction, so one reciprocal square root (FSRRA) a light a vertex.

### 2. The cull: light spheres against the tile grid

Once a frame, for the moving lights only (static ones are in the room cells, part 5):

1. **View cull.** `sh4der_viewcull_sph_prepare` once, then `sh4der_viewcull_sph_test` on the moving lights' spheres (`{x, y, z, r}`, the layout it takes). Under SH4ZAM this is `ksma_planes6_cull_batch`: one FTRV and two FIPR a sphere. **Reuse**, no change.
2. **Screen rectangle.** For each light that stands: project its sphere to a screen rectangle (the sphere's bound in x and y from the camera matrix; a sphere that holds the eye covers the whole screen), then in tiles: `tx0 = x0 >> 5` .. `tx1 = x1 >> 5`, the same for y, clamped to 0 .. 19 and 0 .. 14. **New** in the header (plain SH4ZAM calls: `shz_xmtrx_transform_vec4`, `shz_invf`).
3. **Depth.** The tile has no depth range (no depth read on the PVR), so a light is in a tile when its rectangle covers the tile. This keeps lights behind a wall. The room cells (part 5) are what keep them out; see part 4.
4. **The list.** Each tile keeps the four lights with the largest `rgb max x r² / (distance to eye)²` (a rough share of the screen's light; proposed). A fifth is dropped from that tile and counted (`dropped`, for the histogram).

Planes as a whole tile column (the six-plane frustum of one tile, through `ksma_planes6_sphere`) were weighed and left out: 300 tiles x 6 planes is 300 tests a light where the rectangle is four compares. **Reuse not taken**, on cost.

### 3. The shade: a vertex from its list

What exists, checked in `third_party/kosmaths` today:
- `ksma_light_rgb4_batch` (`ksma_light.h`): four **directional** lights as the rows of XMTRX, coloured, one FTRV a vertex, ambient added, unclamped.
- `ksma_normal_lit4` (`ksma_normal.h`): four **directional** lights on packed 10-bit normals, a byte a light.

Both take a light's direction as fixed for the whole batch. A point light's direction changes with every vertex, so neither does the job as it is. Their idea does carry over. With the four lights' positions `L_k` as the rows of XMTRX:
- FTRV of the normal `N` gives the four `N . L_k`;
- FTRV of the position `P` with the **same** matrix gives the four `L_k . P`;
- one FIPR gives `N . P`, one gives `P . P`.

Then, a light: `N . (L_k - P) = N.L_k - N.P`, and `d² = |L_k|² - 2 L_k.P + P.P` (the `|L_k|²` made once a list). Lambert is `max(0, N.(L-P)) x FSRRA(d²)`, the falloff from `d²` with one reciprocal of `r²` made once. Two FTRV, two FIPR and four FSRRA a vertex, the matrix loaded once a list.

So: **new**, a `ksma_light_point4_batch` in `kosmaths` (its own name, because SH4ZAM has no point-light batch; searched `shz_` for one before this was written, to search again before code), with its plain-C reference `_c` and a host test that the two agree. Its output is the same as `ksma_light_rgb4_batch`'s (RGB floats, ambient added), so the client packs it the same way. It is not an override of `rgb4` (that one stays as it is).

The batch is a run of vertices that share one list. A mesh's vertices are sent in tile order, or the client groups them by list (part 4 makes that a room's list, which is the common case).

### 4. The seam: one triangle over tiles with different lists

A triangle is drawn once, with its three vertices' colours. If its vertices sit in tiles with different lists, each vertex has different lights, and a lamp that lights one corner and not the next shows as a hard line where the lists change. Large floor and wall triangles in a shooter make this common.

Options weighed:
- **Tessellation.** Cut big triangles to tile size. Fixes it, at many more vertices; the cost is the PVR's and the SH-4's both.
- **Union over the triangle's tiles.** Light all three vertices with the union of the tiles' lists. Correct, but the union can be more than four, and every triangle needs its own list.
- **Room cell lists** (the choice). A vertex takes the list of the **room cell** it is in, not the screen tile. A cell is a box of the level (part 5). A triangle in one cell has one list: no seam. A triangle across two cells is cut at the cell's wall by the level tool once, at build (cells are walls and floors of the level, so most triangles already end there).

The screen tiles are then only for the moving lights: a cell's list is its baked static lights plus the moving lights whose tile rectangle meets the cell's screen rectangle and whose sphere meets the cell's box (`sh4der_viewcull_box`-style box test, one a light a cell in view). The moving lights are few (torch, flash, one a room), so this is a few dozen tests a frame. A cell holds 4 lights at most, the moving ones first when there are more (the torch must never be dropped).

Seams that remain: between two cells whose lists differ (a lamp in one room, not the next). That is a wall or a doorway, where a light change is expected. A light that reaches through a doorway is listed in both cells at bake.

### 5. The baked form for static lights: room cell lists at load

**What a cell is.** A cell is a room, or a room cut into equal pieces of a fixed size. The client's level already holds what fplus needs (a rectangle and a height a room, lights grouped by room), so fplus takes the client's rooms and makes no level format of its own:
- a room, a closet (a small room off a room: its own cell) and a corridor (a rectangle from its path) are each one box: `lo = {x0, floor, z0}`, `hi = {x1, floor + height, z1}`;
- a box longer than `SH4DER_FPLUS_CELL_M` on a side is cut into equal pieces no longer than that (a proposed size, to be chosen from the histogram on a console; NOT RUN), so a long hall does not share four lights along its whole length;
- every cell remembers the room it came from, and the rooms it opens onto (doors, corridor ends: the client gives these pairs).
- An outdoor area lit by the sun has no point-light cells: the sun is a directional light (`ksma_light_rgb4_batch` as it is).

At load (or at the client's bake, written into its generated data):
1. The client gives its cells as above.
2. Each static light is tested against each cell's box (sphere against box), and kept only in a cell of **its own room or a room that opens onto it** (a light does not shine through a solid wall). Kept in a cell are the four largest by the same score as part 2, measured from the cell's centre.
3. Each cell keeps a 16-bit list (4 x 4 bits) and its prepared light matrix (`|L_k|²`, `1/r²`), so nothing for the static lights is made again while they stand.

A client's level with its lights already in one run a room (the room's lights contiguous in one array) maps straight onto this: the cell's candidates are its room's run and its neighbours' runs.

**Static lights that change.** A static light that a trigger turns on or off, or that flickers or pulses in colour but does not move, stays STATIC: its place and its list stand. Its colour is a per-frame value the shade reads, and the cells that hold it are lit again on the frame it changes (and every frame while it flickers). Only a light whose position moves is MOVING.

A static vertex (a wall, a floor) lit only by static lights can be lit once at load and kept: its colour never changes. Only vertices in cells that hold a moving light this frame are lit again. That is the main saving.

### 6. The torch, weapon fire and the room's moving light

All three are MOVING lights in the same array, through the same cull and the same shade.

- **The torch.** `sh4der_torch` stays as it is: a carve on the screen with a fog bend, no world light. fplus adds a point light at the torch's place in the world, a short way in front of the eye, with its reach from `SH4DER_TORCH_NEAR_WU` (7.0 world units, the torch's own near add reach), brightness times the torch's power and gate (`sh4der_torch` already keeps them). The two together: the carve darkens what is outside the beam, fplus lights the walls inside it. Whether the point light alone (no cone) reads as a torch is OPEN.
- **Weapon fire.** One light at the muzzle, alive for the flash only: `SH4DER_FPLUS_FLASH_FRAMES` 2 by default (ADVISED, NOT RUN; the client's figure, a parameter), its colour and radius the client's. It may share the slot with the next shot's flash.
- **One per room.** The client names it; it lives in that room's cells. A second one in the same room is the client's choice to refuse (the STATIC LIGHT note).

Order in a cell's list: torch, flash, the room's moving light, then the static lights by score. The cap stays 4.

### 7. Cost model

Every line is NOT RUN; the counts are what the console run measures.

| Quantity | How it is measured | Status |
|---|---|---|
| Cull time a frame (view cull, rectangles, cell tests) | SH-4 timer round the cull, ms | NOT RUN |
| Shade time a frame | timer round the point-light batches, ms | NOT RUN |
| Vertices lit a frame, and vertices kept from load | counters in the shade | NOT RUN |
| Lights a tile, and lights a cell: a histogram 0, 1, 2, 3, 4, dropped | counters after the cull | NOT RUN |
| Time a vertex of the point-light batch against `ksma_light_rgb4_batch` | the same vertex count, both | NOT RUN |
| Lights dropped by the cap of 4, a frame | the `dropped` counter | NOT RUN |

Counts from the design (ESTIMATE, not timed): a lit vertex is two FTRV, two FIPR, four FSRRA and about 20 multiplies and adds; the cull is one FTRV and two FIPR a moving light, a rectangle and a few box tests. With the static walls kept from load, the cost follows the number of vertices near a moving light, not the level's size.

The run that decides it: a corridor walk with the torch on, then a fire fight with the flash every frame; read the cull and shade ms, the histogram, and whether any light was dropped.

### 8. Host test plan

`test/fplus_test.c`, on SH4ZAM's software back end, in `make test`:

1. **The point-light batch against its reference.** `ksma_light_point4_batch` against `_c`, random normals, positions and four lights, within a set tolerance a channel; in `kosmaths`'s own host tests too.
2. **Against a double-precision answer.** A vertex's light from 1 to 4 point lights against the formula in double; zero exactly at and beyond `r`; zero for a light behind the surface.
3. **Tile rectangles.** A sphere's tile rectangle covers every tile its projected sphere touches (sampled against points on the sphere), and is the whole screen when the eye is inside it.
4. **The list.** Never more than 4; the moving lights before static; the torch never dropped; the same list for the same input (no order effect).
5. **Cell bake.** A light listed in a cell reaches its box; a light not listed does not, or is below the top four; a light through a doorway is in both cells.
6. **No seam inside a cell.** Every vertex of a triangle inside one cell gets the same list.
7. **Kept static colours.** A static vertex's colour at load equals its colour lit again each frame while no moving light is near.
8. **Bad input.** A zero or negative radius, NaN in a position: the light is refused and nothing is written.

A Dreamcast compile check (`test/dc_inline_check.c`, `make dc`) for the inline batch, as for the shake.

## Decisions so far (the owner can override)

- 16 lights (`SH4DER_FPLUS_LIGHTS` 16).
- The torch is a point light in front of the eye beside the carve; a cone only if the first look on a console needs it.
- The four-light score stays as written. **Tuning item:** look at it on screen.
- Cells are the client's rooms, or rooms cut at a fixed size (part 5).
- The flash length is a parameter, 2 frames by default (ADVISED, NOT RUN).

## Open questions

- `SH4DER_FPLUS_CELL_M`, the size a long room is cut at: to be picked from the lights-a-cell histogram on a console.
- The largest light radius fplus allows. The client's level format waits on this number; it comes from the cost run, not from the design.
- Moving lights in a cell's list ahead of static ones may push a room's brightest lamp out while the torch is on. Check on screen whether the wall it lit goes too dark.

## Draft: guide entry (for `wiki/start-here/genre-light-and-glow.md`)

> **Many small lights in the dark [fplus].** Lamps, a torch and gunfire, each lighting the walls near it, with at most four on any part of the screen. Lamps that never move are worked out per room when the level loads; the torch, the flash and one moving light a room are added each frame. Try this first: 16 lights, 4 a tile, the static ones baked per room (NOT RUN). [Tiled point lights](../effects/fplus.md).

And one line in `wiki/start-here/what-do-you-want.md`: "I want lamps, a torch and muzzle flashes to light the walls in a dark level" → [Tiled point lights [fplus]](../effects/fplus.md).

## Draft: README rows

Effect table:

| fplus | Tiled point lights: up to 16 point lights, at most 4 on each screen tile or room cell, static lights baked per room at load, the torch, weapon fire and one moving light a room added each frame | `include/sh4der_fplus.h` | wiki/effects/fplus.md |

Tuning table ("The fplus effect"):

| Macro | Default | Meaning | Status |
|---|---|---|---|
| `SH4DER_FPLUS_LIGHTS` | 16 | lights in the list | ADVISED, NOT RUN |
| `SH4DER_FPLUS_PER_TILE` | 4 | lights a tile or a cell | ADVISED, NOT RUN |
| `SH4DER_FPLUS_FLASH_FRAMES` | 2 | frames a weapon flash lights | ADVISED, NOT RUN |
| `SH4DER_FPLUS_CELL_M` | (open) | longest side of a room cell | OPEN |

The README's columns are matched to its table when the header lands; `tools/check_tuning.py` then checks every row against the header.

## Files to touch when code starts

New:
- `third_party/kosmaths/tests/host/`: the point4 test against `_c` and a double-precision answer.
- `include/sh4der_fplus.h`: the light list, the cull, the cell bake, the shade's calls, the STATIC LIGHT note; header only.
- `test/fplus_test.c`: the host tests of part 8.

Changed:
- `third_party/kosmaths/include/kosmaths/ksma_light.h` (the header exists): new `ksma_light_point4_t`, `_make`, `ksma_light_point4_batch` and its `_c` reference (change it in its own repository first, ask its owner, then move the pin here).
- `test/dc_inline_check.c`: calls to the inline batch and the cull.
- `Makefile`: `fplus_test` in `make test`, the header in `dc-check`'s list.
- `README.md`: the effect row and the tuning table above.
- `AGENTS.md`: a "Files" line for the header and its test.
- `wiki/effects/fplus.md` (this page: the design turns into the guide), `wiki/start-here/genre-light-and-glow.md`, `wiki/start-here/what-do-you-want.md`, `wiki/status/maturity.md` (a row, after the maturity review).

## Related

- [Torch [torch]](torch.md): the screen carve the torch light joins.
- [Viewcull [viewcull]](viewcull.md): the sphere cull reused in part 2.
- [Static lights](../methods/static-lights.md): the library's rule.
