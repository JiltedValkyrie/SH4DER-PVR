---
title: "Forward+ shading on the PVR2: what the chip can and cannot do"
tags: [method, pvr, light, hardware, fplus]
updated: 2026-12-02
sources: [demo/psm/PVR_FEATURES.md, demo/psm/POLLY2_NOTES.md, demo/probe/README.md, wiki/hardware/ledger-pvr.md, wiki/hardware/ledger-bus-dma.md, wiki/effects/fplus.md, wiki/effects/normalmap.md, wiki/effects/pvrx.md, wiki/glossary.md, wiki/methods/static-lights.md, include/sh4der_pvrx.h]
---
# Forward+ shading on the PVR2: what the chip can and cannot do

**What you will learn:** what the Dreamcast's graphics chip (the PowerVR2, called the PVR here) does with each triangle and each pixel, which "many lights" routes it can carry, and what each route costs in our own console numbers.

**For:** the people building the lights for the horror shooter, and anyone who asks whether the PVR can light a pixel once per light.

> **In plain words.** The PVR does not run a light program on each pixel. It sorts each triangle into little 32 by 32 pixel squares ([tiles](../glossary.md)) and paints each pixel with the texture, colour, fog and blend that the triangle asks for. A light that moves has to be worked out by the main processor ([SH-4](../glossary.md)) and sent again, or be fitted into one of the chip's few tricks. This page says which tricks exist, what each can and cannot do, and what sending again costs.

This is a fact sheet. Nothing here was built or run for it. The design that would use it is [Tiled point lights](../effects/fplus.md).

## How to read the marks

- **FACT**: read in a primary document or in source we hold. The section or file is given. Sega's *Dreamcast/Dev.Box System Architecture* (SysArc) is cited by section number.
- **MEASURED**: our own run on one real console. The ledger row is given (PVR-, BUS-). An emulator is never evidence.
- **REPORTED**: stated by an outside source (skmp's `polly2-rtl`, KallistiOS notes) and not yet run on our console.
- **DERIVED**: arithmetic on the rows named beside it.
- **OPEN**: not known. The test that would settle it is named.

## 1. The TA, the tiles and what the SH-4 can know

**Short answer:** the tile accelerator (the [TA](../glossary.md)) sorts each triangle into the 32 by 32 pixel tiles its screen area touches. Then the depth and coverage unit (the ISP) walks one tile's list at a time, and the texture and shading unit (the TSP) colours what passes. The SH-4 does not sort triangles, and no register gives its sort result back.

| Fact | Mark |
|---|---|
| A tile is 32 by 32 pixels. A 640 by 480 screen is 20 by 15 tiles, so 300. | FACT (SysArc §3.4.4, `demo/psm/PVR_FEATURES.md` row 3). The 20 by 15 table MEASURED (PVR-156). |
| The region array (one entry a tile) says which lists a tile reads, and whether its depth or colour is kept | FACT (SysArc §3.7.1.3, §3.7.7; PVR_FEATURES row 4) |
| The TA puts each triangle into the lists of the tiles it touches, in video memory | FACT for the role (the region array points at those lists, §3.7.1.3). The list layout is not read here: **OPEN**. |
| The depth buffer lives on the chip, one per tile. No register writes it to memory. | FACT (PVR-083; SysArc §8.4.2 register list) |
| Translucent polygons are sorted per pixel inside a tile, or drawn in the order sent | FACT (SysArc §3.4.2, §3.4.4; PVR_FEATURES row 7) |
| The SH-4 writes the tile table itself (the tile cut for a small target) | MEASURED (PVR-092, PVR-156) |
| A tile full of sorted translucent triangles is the costly case: 256 triangles in one tile take 6,385 µs, against 82 µs spread over the screen | MEASURED (PVR-009) |

**What the SH-4 can know:**
- the grid (20 by 15 at 640 by 480) and the tile table it wrote itself;
- its own vertices, so any tile test it works out for itself (a cull, a cut, a rectangle, as in fplus part 2);
- the TA's error counts for a frame (parameter, object-pointer and other buffers). Our [pvrx](../effects/pvrx.md) layer reads them. The object-pointer events were counted on the console: 46 in one 93-pass run (PVR-132, MEASURED count, cause OPEN).

**What the SH-4 cannot know, in hardware:**
- which triangle landed in which tile list. No register returns it. The lists sit in video memory in the TA's own format. Reading them back means a PVR-DMA download (35 to 37 MB/s, MEASURED: PVR_FEATURES, the pvrx call order), and the layout is not decoded here: **OPEN**.
- what a tile's depth is after it is drawn. The depth buffer does not leave the chip (PVR-083).

## 2. What the fog table is indexed by

**Answer: the pixel's own 1/w, which is its depth from the eye. Only depth from the eye, never a light's distance.**

- The table has 128 entries. The index is the pixel's 1/w times the fog density, clamped to a range. The entry is blended with its neighbour. The result is one blend factor per pixel, which mixes the pixel toward **one** fog colour (`FOG_COL_RAM`). FACT (SysArc §3.4.8.1; PVR_FEATURES row 12). REPORTED: the exact index arithmetic and 16 entries an octave (`third_party/skmp/polly2-rtl/docs/spec/tsp.md:907-931`).
- On our console the index reads about one 6-bit step low against that rule (PVR-049, MEASURED). The table in fog mode 2 passes on the probe (`demo/probe/README.md`, screen 4, build 2, one console).
- **Per-vertex fog:** the blend factor comes from the offset colour's alpha, interpolated across the triangle (FACT, SysArc §3.4.8.2). It is still a blend toward the same fog colour. It is a per-vertex amount, not a light.
- The table can be reloaded between renders, but not while something is drawing (FACT, Holly TA&CORE register note, PVR_FEATURES row 26 and item 5). One table per pass is possible. Its index does not change.

So the fog table is a per-light falloff only for a light sitting at the eye. The [torch](../effects/torch.md) works this way: its fog bend is a function of depth from the eye, and the torch is at the eye. For a light anywhere else, the index is the wrong distance.

## 3. Per light, per pixel, without sending the geometry again

| Route | What it gives per pixel | Limit | Mark |
|---|---|---|---|
| Fog table | A blend by depth from the eye | Eye-centred lights only (section 2) | FACT; MEASURED (PVR-049) |
| Bump unit | `alpha = K1 + K2 sin(s') + K3 cos(s') cos(r' − q')`: a texel's two angles against one light angle | The light is **one value per triangle**: the last (third) vertex's offset colour, not interpolated. A moving light needs a new value on each triangle, which is a resubmission. | FACT (SysArc §3.4.7.3.1; PVR_FEATURES row 11); MEASURED (PVR-045, PVR-047) |
| Modifier volumes | A 1-bit flag per pixel inside a closed volume (OR for inclusion, AND for exclusion), or an intensity factor | A volume is itself a mesh the TA must take in. One factor inside, so falloff only in bands, one volume a band. Two-volume polygons failed on the console (probe screens 2 and 3, build 2; parked, cause not found). | FACT (SysArc §3.4.5); MEASURED: PVR-044 (11,008 px in shadow, 0 wrong, cost not seen) and probe screen 1 (build 2, one console). Modifier volumes are not used in the shadow chain. |
| Render the same list again with another fog table | A second depth code per pixel, with no second TA send | No API in KallistiOS; not tried | **OPEN** (no test yet; the register is SysArc §8.4.2, STARTRENDER) |
| Texture or blend passes | Whatever the texture holds, the same for each light | Each light is another pass over the geometry, so a resubmission | FACT (the blend unit, SysArc §3.7.9.2) |

**Answer:** there is no general route. A per-light falloff per pixel comes free only from the eye-centred fog. A per-light angle on a bump map costs a new value on each triangle, which is a resubmission. A volume is geometry too. The one route that could avoid a resubmission is re-rendering the same list, and that is **OPEN**.

## 4. What one resubmission per light costs

Our console numbers, per vertex sent and per pixel filled:

| Quantity | Figure | Mark |
|---|---|---|
| Send one vertex, record kernels, warm | 159 ns (cold 162 to 182 ns) | MEASURED (BUS-056, one console, 2026-11-29) |
| Send one vertex, `pvr_prim` of pre-packed records | 168 to 260 ns across runs | MEASURED (BUS-001, BUS-054, BUS-055); a gap between runs is not a result |
| Fill, untextured additive layer, full 640 by 480 | 3,112 µs, about 10 ns a pixel | MEASURED (PVR-002); per-pixel figure DERIVED |
| Fill, textured translucent bilinear layer, full screen | 3,989 µs, about 13 ns a pixel | MEASURED (PVR-006); per-pixel figure DERIVED |
| Fill, the hens' multiply quads | 19 to 26 ns a pixel | MEASURED (PVR-141, PVR-154); per-pixel figure DERIVED |
| TA overflow | A frame that overflows loses what was sent. Every sqb11 timing row overflowed, so those timings are void. | FACT (AGENTS.md, pvrx call order, step 5); MEASURED (sqb11 rows, `wiki/methods/sq-vertex-submit.md`) |

**Worked example** (ESTIMATE: arithmetic on the rows above, with the assumptions stated):
- One light's pass sends 2,000 vertices: 2,000 × 0.159 µs = 0.32 ms warm, or 2,000 × 0.260 µs = 0.52 ms with `pvr_prim`.
- A light covering a quarter of the screen (76,800 pixels) fills 0.77 ms at 10 ns a pixel, or 1.0 ms at 13 ns. A full-screen light fills 3.1 to 4.0 ms.
- One quarter-screen light: about 1.1 to 1.5 ms. Four: about 4.4 to 6.1 ms. Ten: about 11 to 15 ms.
- Overdraw (a pixel drawn twice) is not counted, so these are floors.

The library keeps lights static ([static lights](static-lights.md)). For the game, three moving lights are allowed: the torch, weapon fire and one more moving light per room ([fplus](../effects/fplus.md), part 6). Under that allowance each frame resubmits three lights, not many.

**The TA limit:** each resubmitted light adds objects to the TA's lists. How many objects a frame can hold before the bins overflow is **OPEN**. We have counted object-pointer events (PVR-121, PVR-132) but not found a limit. The bin sizes come from `pvr_init` (pvrx call order, step 5).

## 5. The bump unit against our own normal map

**What the unit does.** Per pixel it turns two texel angles and one light angle into a brightness, by the formula in section 3 (FACT, SysArc §3.4.7.3.1). The light is one value per triangle, the offset colour of its last vertex as sent (PVR-045, PVR-047, MEASURED; REPORTED, `third_party/skmp/polly2-rtl/docs/spec/tsp.md:884-889`). The unit works on the console: the probe's bump screen (two pyramids, lit by a light that turns round them, east faces brighter than west) passed on build 2 (`demo/probe/README.md`, screen 5, one console).

**Why our normal-map method does not use it:**
1. **The light is per triangle.** A moving light close to a large floor changes its angle across the floor. The unit cannot show that across one triangle. Our method lights each vertex on the SH-4 and blends grey passes per cell ([normal map](../effects/normalmap.md); `include/sh4der_normalmap.h`).
2. **A moving light means a new light value on every triangle, each frame.** That is a resubmission (section 4). The library's static-light rule avoids it. For a light that stays put, the bump unit is a fine choice.
3. **The traps.** A bump polygon keeps its light across tiles and renders until another polygon sets one, so the offset bit must always be set (REPORTED, polly2 `tsp.md:878-901`; PVR-048 REPORTED). A non-twiddled bump map with bilinear filtering stops the render (SysArc §9, CORE 26). Only bilinear filtering stops the render (REPORTED, polly2 `tsp.md:840-843`); point sampling ran on our console without a hang (PVR-070, MEASURED, one run).
4. **No offset on a bump texel.** The unit's output replaces the texel as the light, so a bump layer adds no ambient on its own (REPORTED, polly2 `tsp.md:860-861`).

**The trade, stated plainly.** The bump unit makes one textured pass. Our method makes several grey passes per lit spot ([normal map](../effects/normalmap.md)). We pay in draws to get a light that moves smoothly across each cell. Measured against the bump unit at equal N·L: **OPEN**.

## 6. Open tests

| Test | Settles |
|---|---|
| Re-render one list with a changed fog table; compare the two targets | Whether a second light code can come without a second send (section 3) |
| Send 10,800 header-only objects in one frame, count TA events with pvrx, and time the SH-4 part; then add a fill | The real cost of each object and the bin limit (section 4) |
| Read one object list back by PVR-DMA and decode its layout | The list layout in section 1. Not needed for the design, only for the detail |
| A small-triangle bump floor against grey passes at equal N·L, on the console | The trade in section 5 |
| A texture upload per light, timed | The cost of a texture change per light (section 5) |

These open items are in [open questions](../open-questions.md) (Q109 to Q111).

## Related

- [Tiled point lights](../effects/fplus.md): the design that uses this sheet.
- [Static lights](static-lights.md): the library's rule, and the game's allowance for moving lights.
- [Normal map](../effects/normalmap.md): our method against the bump unit.
- [Bump compare chain](../shadows/bump-compare-chain.md): the bump unit used as a depth compare.
- [Direct store-queue submit](sq-vertex-submit.md): the vertex send costs.
- [pvrx](../effects/pvrx.md): the TA's error counts and the wait.
