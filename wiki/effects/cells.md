---
title: "Voronoi Cells from the Depth Test"
tags: [effect, cells, voronoi, fog, render-target, routine]
updated: 2026-12-07
sources: [include/sh4der_cells.h, test/cells_test.c, demo/pvrhacks/ph_cells.h, demo/pvrhacks/ph_s4.c, wiki/reference.md "The cells effect", wiki/research/pvr-fixed-function-hacks.md]
---
# Voronoi Cells from the Depth Test

![Pale ice floes with blue rings across them, seen from low down](../images/cells.png)

**What you will learn:** how to make the PVR draw a moving cell pattern each frame (a Voronoi pattern, where every pixel belongs to the nearest of many points) with no work per pixel on the SH-4; the calls in order; and what goes wrong when a step is off.
**For:** a programmer who wants ice floes, cracked mud, scales, stained glass or cellular noise that moves, as a texture for a floor, a wall or a shield.

> **In plain words.** Put a cone on every point, tip up, all the same shape, and look down on them from above. Where two cones cross, the higher one hides the lower one, and the line where they cross is exactly half way between their two points. Seen from above, each point owns the patch of ground nearer to it than to any other point: that is the cell pattern. The PVR's depth test does the hiding for you. Each point is sent as a flat fan of triangles whose depth is highest at the point and falls toward the rim, and the depth test keeps the highest one at every pixel. To draw the gaps between the cells, the fog table is used as a lookup: fog is read from each pixel's depth, and on a cone the depth is the pixel's distance from its point, so a table that turns to fog far from the point paints the seams. In the ICE FLOES scene of the PVR hacks disc, 32 drifting points make a sheet of ice floes with dark water between them.

## Try this first

These are the header's defaults (README "Cells tuning"):

| Setting | Value |
|---|---|
| `SH4DER_CELLS_SIDES` | 16 sides per cone: close to round |
| `SH4DER_CELLS_RADIUS` | 96 pixels per cone: past the farthest pixel any cell owns |
| `SH4DER_CELLS_TIP_W` and `SH4DER_CELLS_RIM_W` | 1/w 2.0 at the point and 0.5 at the rim |
| `SH4DER_CELLS_FAR` | 64: the fog table's far depth |
| Points | 32 in a 256 x 256 RGB565 render target, which tiles |
| Seams | `sh4der_cells_fog_table` with fog from 0.26 to 0.36 of the radius |

1. At load, compile the cones' header with `sh4der_cells_hdr(&hdr, 1)`, set the fog colour, the far depth and the table.
2. Each frame, send every point's cone into the render target with `sh4der_cells_wraps` and `sh4der_cells_cone`.
3. Draw the target as a texture wherever you want the pattern.

Header: [sh4der_cells.h](../../include/sh4der_cells.h). The test program is `test/cells_test.c`, run by `make test`. The client is the ICE FLOES scene of the PVR hacks disc (`demo/pvrhacks/ph_s4.c`, the scene's model in `ph_cells.h`). Guide: [Genre guide: surfaces and materials](../start-here/genre-surfaces-and-materials.md).

## What it does

| Step | Who does it | What happens |
|---|---|---|
| 1. Places | SH-4, each frame | Each point's place in the picture. A point near an edge is also placed across that edge (`sh4der_cells_wraps`), so the picture tiles. |
| 2. Cones | SH-4, each frame | Each place becomes a fan of triangles round it (`sh4der_cells_cone`): 1/w at the point, the rim's 1/w at the outside corners, one flat colour. 3 vertices per triangle, 16 triangles per cone. |
| 3. Nearest point | PVR | With the depth compare GREATER and depth write on, each pixel keeps the cone with the largest 1/w. 1/w falls in a straight line across each triangle, so the largest 1/w is the nearest point. |
| 4. Seams | PVR | Table fog is looked up with each pixel's 1/w, which on a cone is its distance from the point. The table turns that distance into the fog colour's share: none near the point, all of it near the rim. |
| 5. Use | PVR | The target is a texture like any other: tiled over a floor, wrapped on a shield, filtered. |

Nothing is read back: the screen reads the target directly. The read-back is only for checking.

## When to use it

- A cell pattern that moves every frame: ice floes, a cracked lake bed drying, scales that ripple, a force shield's cells, lava crust, stained glass that shifts.
- Cellular noise for water or a surface that must never repeat in time.
- Not for a pattern that never moves: bake it into a texture once instead.
- Not when another effect in the same frame needs its own fog table: there is only one.

## How to add it

What you need: the points' places each frame, a render target the size of the pattern, the fog table to yourself for that render, and the pvrx layer for the waits ([PVR Extensions](pvrx.md)).

### At load

1. Allocate the render target: 256 x 256 RGB565 is 128 KB.
2. Compile the cones' header: `sh4der_cells_hdr(&hdr_fog, 1)` with table fog, and `sh4der_cells_hdr(&hdr_flat, 0)` without it if you want the cells with no seams.
3. Set the seams' colour with `pvr_fog_table_color(1, r, g, b)`.
4. Fill the table with `sh4der_cells_fog_table(tbl, SH4DER_CELLS_FAR, SH4DER_CELLS_TIP_W, SH4DER_CELLS_RIM_W, d0, d1, 0)`: no fog up to `d0` of the radius, all fog from `d1`.
5. With the PVR idle (`sh4der_pvrx_wait_idle`), load it: `pvr_fog_far_depth(SH4DER_CELLS_FAR)`, then `pvr_fog_table_custom(tbl)`.
6. Set the background colour to the seams' colour. A pixel no cone reaches then looks like a seam, not a hole.

### Each frame

7. Move the points.
8. For each point, `sh4der_cells_wraps(x, y, SH4DER_CELLS_RADIUS, 256, ox, oy)` gives 1 to 4 places. At each place, `sh4der_cells_cone(rec, ox[k], oy[k], SH4DER_CELLS_RADIUS, SH4DER_CELLS_SIDES, 0, SH4DER_CELLS_TIP_W, SH4DER_CELLS_RIM_W, colour)` fills 48 records.
9. Begin a scene into the target: `pvr_scene_begin_rtt(target, 256, 256, 256)`. In its opaque list, send the header once, then the records: three to a strip, the third of each ended.
10. End the scene through `sh4der_pvrx_scene_finish`, and wait with `sh4der_pvrx_wait_idle` before the screen's scene samples the target.

### Code sketch

```c
#include "sh4der_cells.h"
#include "sh4der_pvrx.h"

static pvr_poly_hdr_t hdr_fog;
static sh4der_sqsend_rec_t rec[3u * SH4DER_CELLS_SIDES];

void cells_pass(pvr_ptr_t target, const float (*pt)[2], const uint32_t *colour, unsigned points) {
    unsigned i, k, n, m;
    float ox[4], oy[4];

    pvr_scene_begin_rtt(target, 256, 256, 256);
    pvr_list_begin(PVR_LIST_OP_POLY);
    pvr_prim(&hdr_fog, sizeof hdr_fog);
    for (i = 0; i < points; i++) {
        m = sh4der_cells_wraps(pt[i][0], pt[i][1], SH4DER_CELLS_RADIUS, 256.0f, ox, oy);
        for (k = 0; k < m; k++) {
            n = sh4der_cells_cone(rec, ox[k], oy[k], SH4DER_CELLS_RADIUS, SH4DER_CELLS_SIDES, 0.0f,
                                  SH4DER_CELLS_TIP_W, SH4DER_CELLS_RIM_W, colour[i]);
            pvr_prim(rec, n * sizeof rec[0]);   /* records are the same 32 bytes as pvr_vertex_t */
        }
    }
    pvr_list_finish();
    sh4der_pvrx_scene_finish();
    sh4der_pvrx_wait_idle();
}
```

The sketch sends each cone with one `pvr_prim`; the ICE FLOES scene sends them through the store-queue sender ([Direct store-queue submit](../methods/sq-vertex-submit.md)).

## Settings

| Name | Value | What it does |
|---|---|---|
| `SH4DER_CELLS_SIDES` | `16u` | Sides of a cone. 16 is close to round; 3 to 6 give straight, crystal-like borders |
| `SH4DER_CELLS_SIDES_MAX` | `32u` | The most sides `sh4der_cells_cone` takes |
| `SH4DER_CELLS_RADIUS` | `96.0f` | A cone's radius in pixels. Too short and holes open between cells far from every point |
| `SH4DER_CELLS_TIP_W` | `2.0f` | 1/w at the point |
| `SH4DER_CELLS_RIM_W` | `0.5f` | 1/w at the rim |
| `SH4DER_CELLS_FAR` | `64.0f` | The fog table's far depth: the table is read at 1/w x 64 |
| `SH4DER_CELLS_TABLE` | `129u` | Entries of KallistiOS's custom fog table |

`sh4der_cells_fog_table`'s own arguments set the seams: `d0` and `d1` (where the fog starts and where it is whole, as shares of the radius) and `bands` (rings of fog round each point).

## Variants

| Variant | What changes |
|---|---|
| No seams | The header without fog: each pixel takes the nearest point's colour and nothing else. |
| Few sides | 4 sides give diamonds and squares, 6 a honeycomb. |
| Uneven cones | Each point its own rim 1/w: a steeper cone loses ground to its neighbours, so cells grow and shrink at each other's cost (a weighted pattern). |
| Stop-motion | The points move only every eighth frame. |
| Contour rings | `bands` 1 to 3: rings of equal distance round every point, like a contour map. |
| Thin seams | A narrower `d0` to `d1`, set later on the radius. |
| Which point | Each cone's colour holds its point's number: read back, every pixel says which point owns it. |

## What each mistake looks like

The ICE FLOES scene has a key for each of these.

| Mistake | What you see |
|---|---|
| A depth range too narrow (1/w from 1 to 0.9999) | The depth buffer has too few steps between tip and rim: the borders between cells jag and the wrong cone wins in patches. |
| Too few sides | The cells' borders and the seams take the polygon's shape. |
| A cone's radius too short | Holes where no cone reaches, in the background colour. |
| No copies across the edges | The pattern does not tile: a straight seam where the texture repeats. |
| More than 3 bands | The table has about 9 entries in the first third of the radius, so finer rings fall between entries and come out broken. |

## Pitfalls

- **The fog table belongs to the whole chip.** Load it only while no render runs (`sh4der_pvrx_wait_idle` first). Any other polygon in the frame with table fog on reads the same table.
- **Culling off.** A cone's triangles wind both ways once it is wrapped; the header turns culling off for you.
- **Turn dithering off while the target is read back.** Only the read-back needs it.
- **The table is in octaves.** It has 16 entries for each doubling of 1/w: dense near the rim, coarse near the point. Keep detail in the table to the outer half of the radius.
- **The background is a cell too.** A pixel no cone reaches shows the background colour: set it to the seams' colour.

## Related

- [Bump-Lit Faces](bumplit.md): the scene before it on the same disc, another render target the PVR fills in place of the SH-4.
- [X-Ray Silhouettes](xray.md): the depth test in plain code that this page's test uses to check the cones.
- [PVR Extensions](pvrx.md): the waits and the read-back.
- [PVR fixed-function hacks](../research/pvr-fixed-function-hacks.md): the research page this trick comes from.
- [Genre guide: surfaces and materials](../start-here/genre-surfaces-and-materials.md).
