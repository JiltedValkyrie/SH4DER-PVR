---
title: "Off-screen skip [viewcull]: leave out what the camera cannot see, and how to add it"
tags: [effect, viewcull, routine, camera]
updated: 2026-12-06
sources: [include/sh4der_viewcull.h, include/sh4der_fxbase.h, demo/psm/psm_scene.h, README.md "The viewcull helper", README.md "Viewcull tuning"]
---
# Off-screen skip [viewcull]: leave out what the camera cannot see, and how to add it

**What you will learn:** how to test a box or a grid of points against the camera's view before you place them on the screen, what each call returns, and what to do with the answer.
**For:** a programmer whose ground, terrain or object list is placed on screen again every frame the camera moves.

> **In plain words.** Before a point can be drawn, the SH-4 has to work out where it lands on the screen. For a big ground or terrain grid, most of the points are often off screen, and placing them is wasted work. This helper draws a box round a group of points and asks one quick question: is the whole box off screen? If the answer is yes, none of its points need placing. Nothing on screen changes. The work simply goes down when the camera turns.

## Try this first

1. Keep the block size at `SH4DER_VIEWCULL_BLOCK` 4. A block is 4 x 4 cells of a grid, which is 5 x 5 points.
2. Once a frame, after the camera is set: `sh4der_viewcull_prepare(&vc, m, znear, zfar)`. `m` is the camera's world-to-clip matrix in column order, `znear` must be above 0, and `zfar` is the draw distance (0 for none).
3. For a grid of points: `sh4der_viewcull_grid(&vc, pts, rows, cols, SH4DER_VIEWCULL_BLOCK, seen)`, then place only the points of blocks marked 1.
4. For one object: `sh4der_viewcull_fit` makes its box from its points, and `sh4der_viewcull_box` returns 0 to skip it.

Header: [include/sh4der_viewcull.h](../../include/sh4der_viewcull.h). The effect world's column walk uses the same box test: [Effect world [fxbase]](fxbase.md). Guide: [Genre guide: tools and safety](../start-here/genre-tools-and-safety.md) lists it with the other helpers, and [What do you want to make?](../start-here/what-do-you-want.md) shows the rest.

## What it does

The screen's edges, the near plane and the draw distance are six flat planes in world space. `sh4der_viewcull_prepare` makes them from the camera's matrix rows.

- **A box** (`sh4der_viewcull_box`) is out of view when it lies wholly outside one plane. For each plane, the test takes the box corner that reaches farthest inward and works out its side with two dot products (FIPR on the SH-4). It does not transform all eight corners. A box that is within rounding of a plane is kept, and so is any box whose numbers are not finite.
- **A grid** (`sh4der_viewcull_grid`) cuts a rows x cols grid of points into blocks of `SH4DER_VIEWCULL_BLOCK` cells a side. Each block gets a box made from its own points, so the box holds every triangle drawn between them. The result is one byte a block: 1 keep, 0 skip.
- **Spheres** (`sh4der_viewcull_sph_*`) test many blocks or boxes in one batch. Each box is given a sphere round it, and the spheres go through the six planes together. A sphere is a little looser than its box, so it keeps every block the box keeps, and a few more.

The box and grid tests do not touch the SH-4's matrix register (XMTRX), so your matrix stays loaded. The sphere batch does load XMTRX.

The helper draws nothing. It only tells you which parts can be seen, so the picture does not change.

## When to use it

- **Use it** when the camera turns and a large set of points is placed every frame: a ground window, a terrain or heightfield grid, or a list of objects that each have a box.
- **Use the box test** for one object, or for a list of objects that each have a box.
- **Use the grid test** for a regular grid of points, where whole blocks can be skipped.
- **Use the sphere batch** when you have many boxes or blocks to test at once, and you can load your matrix again afterwards.
- **Small scenes.** The saving is the points and cells of the blocks the view leaves out, so a scene with few points has little to leave out.
- **It does no occlusion.** A wall or a hill in front of a box is not seen. Only the view's planes are tested.

## How to add it

What you need first: your camera's world-to-clip matrix as 16 floats in column order, with W (the view depth) in the fourth row. `sh4der_psm_cam_rows` writes this form. You also need your points as `float[3]` in world units.

### Each frame

1. Once the camera is set, call `sh4der_viewcull_prepare(&vc, m, znear, zfar)`. It returns 0 for a missing or non-finite matrix, and then everything is kept.
2. For a grid, `sh4der_viewcull_grid_blocks(rows, cols, SH4DER_VIEWCULL_BLOCK, &nbr, &nbc)` gives the number of blocks, so you can size `seen`. Then `sh4der_viewcull_grid(&vc, pts, rows, cols, SH4DER_VIEWCULL_BLOCK, seen)` fills it.
3. Place the points of seen blocks only. A cell (r, c), with r below rows - 1 and c below cols - 1, belongs to block `sh4der_viewcull_grid_index(r, c, SH4DER_VIEWCULL_BLOCK, nbc)`.
4. For an object: `sh4der_viewcull_fit(points, count, lo, hi)`, then `sh4der_viewcull_box(&vc, lo, hi)`. Draw the object when the result is 1.
5. For spheres: call `sh4der_viewcull_sph_prepare(&sp, &vc)` once after `prepare`. Then either `sh4der_viewcull_grid_sph` for a grid, or `sh4der_viewcull_sph_ball` for each box followed by one `sh4der_viewcull_sph_test` for all of them. Both load XMTRX. Load your camera's matrix again before you transform anything else.

### Code sketch

```c
#include "sh4der_viewcull.h"

#define ROWS 24u
#define COLS 24u
#define BS   SH4DER_VIEWCULL_BLOCK

static float ground[ROWS * COLS][3];   /* world units, row by row */
static uint8_t seen[64];               /* at least sh4der_viewcull_grid_blocks() bytes */
static sh4der_viewcull_t vc;

/* m: the camera's world-to-clip rows, column order (the form sh4der_psm_cam_rows writes). */
void place_ground(const float m[16], float znear, float zfar) {
    unsigned nbr, nbc, r, c;

    sh4der_viewcull_prepare(&vc, m, znear, zfar);       /* returns 0 when m is bad: then all is kept */
    sh4der_viewcull_grid(&vc, ground, ROWS, COLS, BS, seen);
    sh4der_viewcull_grid_blocks(ROWS, COLS, BS, &nbr, &nbc);
    for (r = 0; r + 1 < ROWS; r++)
        for (c = 0; c + 1 < COLS; c++)
            if (seen[sh4der_viewcull_grid_index(r, c, BS, nbc)]) {
                /* place the four corners of cell (r, c) here */
            }
}

/* 1: draw the object; 0: skip it. pts: n points, n at least 1. */
int object_visible(const float (*pts)[3], unsigned n) {
    float lo[3], hi[3];

    sh4der_viewcull_fit(pts, n, lo, hi);
    return sh4der_viewcull_box(&vc, lo, hi);
}
```

## Settings that matter

| Name | Default | What it does |
| --- | --- | --- |
| `SH4DER_VIEWCULL_BLOCK` | 4 | Cells a side of a grid's block. A smaller block leaves out more and needs more boxes. A larger block needs fewer boxes and leaves out less. |
| `znear` (argument to prepare) | passed by you | The near plane, in the matrix's units. Must be above 0. |
| `zfar` (argument to prepare) | passed by you | The draw distance. Pass 0 for no far plane. |

Memory: one `sh4der_viewcull_t` in RAM for the frame, and one byte of `seen` for each block. No video memory.

## Pitfalls

- **Do not read a placed value from a block that was left out.** Its points were not placed this frame, so their screen values are old or unset.
- **Matrix layout.** `m` is in column order, and W must be the fourth row. A matrix in another layout culls the wrong boxes.
- **A failed prepare keeps everything.** `sh4der_viewcull_prepare` returns 0 for a NULL or non-finite matrix. The box and grid tests then keep every box. Check the return value if you need to know.
- **A kept block can still be partly off screen.** Your own cell tests still run on the cells of kept blocks.
- **Planes only.** Nothing in the test knows about walls or hills in front of a box.
- **The sphere calls load XMTRX.** `sh4der_viewcull_sph_test` and `sh4der_viewcull_grid_sph` put the planes in the matrix register. Load your camera's matrix again before you place a point.
- **A sphere keeps more.** It is looser than its box. Use the box when one box is enough, and the sphere batch when you need many tests at once.
- **Size `seen` first.** The grid writes one byte per block. Ask `sh4der_viewcull_grid_blocks` for the count before you allocate.
- **`sh4der_viewcull_fit` needs at least one point.** With none, the box it gives is not a box.

## Related

- [Sun shadow map [psm]](psm.md): the shadow demo can place its ground window's blocks through this test (`PSM_PLACE_GROUND`, not in its default placement) and its blocks as spheres (`PSM_PLACE_SPHERE`, also off by default; `demo/psm/psm_scene.h`).
- [Effect world [fxbase]](fxbase.md): the same box test skips the columns of falling particles that the view cannot see.
- [Send checks [guard]](guard.md): the checks that drop slivers and zero-area triangles after a grid is placed.
- [Genre guide: tools and safety](../start-here/genre-tools-and-safety.md), [What do you want to make?](../start-here/what-do-you-want.md).
