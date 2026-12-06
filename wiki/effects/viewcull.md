---
title: "Off-screen skip [viewcull]: leave out what the camera cannot see, and how to add it"
tags: [effect, viewcull, routine, camera]
updated: 2026-12-06
sources: [include/sh4der_viewcull.h, include/sh4der_fxbase.h, demo/psm/psm_scene.h, README.md "The viewcull helper", README.md "Viewcull tuning"]
---
# Off-screen skip [viewcull]: leave out what the camera cannot see, and how to add it

**What you will learn:** how to test a box, or a grid of points, against the camera's view before you place those points on the screen. You will also see what each call gives back, and what to do with the answer.
**For:** a programmer whose ground, terrain or object list is placed on screen again every frame the camera moves.

> **In plain words.** Before a point can be drawn, the SH-4 (the Dreamcast's main processor) has to work out where it lands on the screen. For a big ground or terrain grid, most of the points are often off screen, and placing them is wasted work. This helper draws a box round a group of points and asks one quick question: is the whole box off screen? If the answer is yes, none of its points need placing. Nothing on screen changes. The work simply goes down when the camera turns.

## Try this first

1. Keep the block size at `SH4DER_VIEWCULL_BLOCK` 4. A block is 4 x 4 cells of a grid, which is 5 x 5 points.
2. Once a frame, after the camera is set, call `sh4der_viewcull_prepare(&vc, m, znear, zfar)`. Here `m` is the camera's world-to-clip matrix (the matrix that maps world positions into the camera's view), in column order. `znear` must be above 0, and `zfar` is the draw distance (0 for none).
3. For a grid of points, call `sh4der_viewcull_grid(&vc, pts, rows, cols, SH4DER_VIEWCULL_BLOCK, seen)`. Then place only the points of blocks marked 1.
4. For one object, `sh4der_viewcull_fit` makes its box from its points, and `sh4der_viewcull_box` returns 0 to skip it.

Header: [include/sh4der_viewcull.h](../../include/sh4der_viewcull.h). The effect world ([Effect world [fxbase]](fxbase.md)) uses the same box test to skip its columns of falling particles that the view cannot see. A column is one square of ground with its own particles. For the guide, see [Genre guide: tools and safety](../start-here/genre-tools-and-safety.md), which lists this helper with the others, and [What do you want to make?](../start-here/what-do-you-want.md), which shows the rest.

## What it does

The view is bounded by six flat planes in world space: the four screen edges, the near plane and the draw distance. `sh4der_viewcull_prepare` makes the planes from the camera's matrix rows.

- **A box** (`sh4der_viewcull_box`) is out of view when it lies wholly outside one of the planes. For each plane, the test takes the corner of the box that sticks farthest into the view, and works out which side of the plane it is on, using two dot products (FIPR, the SH-4's dot-product instruction). It does not transform all eight corners. A box that is within rounding error of a plane is kept. So is any box whose numbers are not finite.
- **A grid** (`sh4der_viewcull_grid`) cuts a grid of points, rows by cols, into blocks that are `SH4DER_VIEWCULL_BLOCK` cells on each side. Each block gets a box made from its own points, so the box holds every triangle drawn between them. The result has one byte for each block: 1 means keep it, and 0 means skip it.
- **Spheres** (the `sh4der_viewcull_sph_*` calls) test many blocks or boxes in one batch. Each box is given a sphere that wraps round it, and the spheres are tested against the six planes together. A sphere is a little looser than its box, so it keeps every block the box keeps, and a few more.

The box and grid tests leave the SH-4's matrix register (XMTRX) alone, so the camera matrix you have loaded stays loaded. The sphere batch does load XMTRX.

The helper draws nothing. It only tells you which parts can be seen. The picture itself does not change.

## When to use it

- **Use it** when the camera turns and a large set of points is placed every frame: a ground window, a terrain or heightfield grid (a grid of heights), or a list of objects that each have a box.
- **Use the box test** for one object, or for a list of objects that each have a box.
- **Use the grid test** for a regular grid of points, where whole blocks can be skipped.
- **Use the sphere batch** when you have many boxes or blocks to test at once, and your program can load its camera matrix again afterwards.
- **Small scenes.** The saving comes from the points and cells in the blocks the view leaves out. A scene with few points has little to leave out.
- **It does no occlusion.** Occlusion means one thing hiding another. A wall or a hill in front of a box is not noticed. Only the view's planes are tested.

## How to add it

What you need first: your camera's world-to-clip matrix as 16 floats, in column order. Column order means the numbers run down one column, then the next. Entry `m[4 c + r]` is the number in column `c` and row `r`, both counted from 0. Row 3 holds W, the depth into the view, so its four numbers are `m[3]`, `m[7]`, `m[11]` and `m[15]`. `sh4der_psm_cam_rows` writes the matrix in this form. You also need your points as `float[3]` values (x, y, z) in world units.

### Each frame

1. Once the camera is set, call `sh4der_viewcull_prepare(&vc, m, znear, zfar)`. It returns 0 when the matrix is missing or has a value that is not finite. Then everything is kept.
2. For a grid, `sh4der_viewcull_grid_blocks(rows, cols, SH4DER_VIEWCULL_BLOCK, &nbr, &nbc)` gives the number of blocks, so you know how big `seen` must be. Then `sh4der_viewcull_grid(&vc, pts, rows, cols, SH4DER_VIEWCULL_BLOCK, seen)` fills it.
3. Place only the points of blocks marked 1 in `seen`. A cell (r, c) is the square of the grid between four neighbouring points. Its r is less than rows - 1, and its c is less than cols - 1. The cell belongs to block `sh4der_viewcull_grid_index(r, c, SH4DER_VIEWCULL_BLOCK, nbc)`.
4. For one object, call `sh4der_viewcull_fit(points, count, lo, hi)` to make its box, with the corners `lo` and `hi`. Then call `sh4der_viewcull_box(&vc, lo, hi)`. Draw the object when the result is 1.
5. For spheres, call `sh4der_viewcull_sph_prepare(&sp, &vc)` once, after `prepare`. Then use one of two routes. For a grid, call `sh4der_viewcull_grid_sph`. For boxes, call `sh4der_viewcull_sph_ball` for each box, then one `sh4der_viewcull_sph_test` for all of them. Both routes load XMTRX, so load your camera's matrix again before you transform anything else.

### Code sketch

```c
#include "sh4der_viewcull.h"

#define ROWS 24u
#define COLS 24u
#define BS   SH4DER_VIEWCULL_BLOCK

static float ground[ROWS * COLS][3];   /* world units, one row after another */
static uint8_t seen[64];               /* at least as many bytes as sh4der_viewcull_grid_blocks() gives */
static sh4der_viewcull_t vc;

/* m: the camera's world-to-clip matrix, in column order (the form sh4der_psm_cam_rows writes). */
void place_ground(const float m[16], float znear, float zfar) {
    unsigned nbr, nbc, r, c;

    sh4der_viewcull_prepare(&vc, m, znear, zfar);       /* returns 0 when m is bad, and then everything is kept */
    sh4der_viewcull_grid(&vc, ground, ROWS, COLS, BS, seen);
    sh4der_viewcull_grid_blocks(ROWS, COLS, BS, &nbr, &nbc);
    for (r = 0; r + 1 < ROWS; r++)
        for (c = 0; c + 1 < COLS; c++)
            if (seen[sh4der_viewcull_grid_index(r, c, BS, nbc)]) {
                /* place the four corners of cell (r, c) here */
            }
}

/* 1: draw the object. 0: skip it. pts: the object's n points, with n at least 1. */
int object_visible(const float (*pts)[3], unsigned n) {
    float lo[3], hi[3];

    sh4der_viewcull_fit(pts, n, lo, hi);
    return sh4der_viewcull_box(&vc, lo, hi);
}
```

## Settings that matter

| Name | Default | What it does |
| --- | --- | --- |
| `SH4DER_VIEWCULL_BLOCK` | 4 | Cells along each side of a grid's block. A smaller block leaves out more, but needs more boxes. A larger block needs fewer boxes, but leaves out less. |
| `znear` (argument to prepare) | passed by you | The near plane, in the matrix's units. Must be above 0. |
| `zfar` (argument to prepare) | passed by you | The draw distance. Pass 0 for no far plane. |

Memory: one `sh4der_viewcull_t` in RAM for the frame, and one byte in `seen` for each block. The helper uses no video memory.

## Pitfalls

- **Do not read a placed value from a block that was left out.** Its points were not placed this frame, so their screen values are old, or were never set.
- **Matrix layout.** `m` must be in column order, with W in the fourth row. A matrix in another layout skips the wrong boxes.
- **A failed prepare keeps everything.** `sh4der_viewcull_prepare` returns 0 for a NULL (empty) or non-finite matrix. After that, the box and grid tests keep every box. Check the return value if you need to know.
- **A kept block can still be partly off screen.** Your own per-cell tests still run on the cells inside kept blocks.
- **Planes only.** The test knows nothing about walls or hills in front of a box.
- **The sphere calls load XMTRX.** `sh4der_viewcull_sph_test` and `sh4der_viewcull_grid_sph` put the view planes into the matrix register. Load your camera's matrix again before you place a point.
- **A sphere keeps more.** It is looser than its box. Use the box when one box is enough, and the sphere batch when you need many tests at once.
- **Size `seen` first.** The grid writes one byte per block. Ask `sh4der_viewcull_grid_blocks` for the count before you allocate `seen`.
- **`sh4der_viewcull_fit` needs at least one point.** With none, the box it gives is not a box.

## Related

- [Sun shadow map [psm]](psm.md): the shadow demo can use this test to place its ground window's blocks (`PSM_PLACE_GROUND`, which is not on by default), and to place its blocks as spheres (`PSM_PLACE_SPHERE`, also off by default; `demo/psm/psm_scene.h`).
- [Effect world [fxbase]](fxbase.md): the same box test skips the columns of falling particles that the view cannot see.
- [Send checks [guard]](guard.md): the checks that drop slivers (very thin triangles) and triangles with no area, after a grid is placed.
- [Genre guide: tools and safety](../start-here/genre-tools-and-safety.md), [What do you want to make?](../start-here/what-do-you-want.md).
