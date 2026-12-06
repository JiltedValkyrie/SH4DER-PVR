---
title: "Texture ripple [uvwarp]: how to shift a texture at each corner of a mesh"
tags: [effect, uvwarp]
updated: 2026-12-06
sources: [include/sh4der_uvwarp.h, README.md "The uvwarp effect (per-vertex texture offset)", test/uvwarp_test.c]
---
# Texture ripple [uvwarp]: how to shift a texture at each corner of a mesh

**What you will learn:** how to make the small table, how each corner's texture coordinate is pushed, which call to use inside a loop over a mesh, and the limits that keep the offset correct.
**For:** a programmer who wants a crawling arc, a rippling banner or a shimmering water strip: a distortion that the PVR (the Dreamcast's graphics chip, see the [glossary](../glossary.md)) cannot do for each pixel.

> **In plain words.** The graphics chip (the PVR, see the [glossary](../glossary.md)) cannot move a texture pixel by pixel, but it can move the point of the texture that each corner of a mesh looks at. This effect pushes each corner's texture coordinate by an amount read from a small table that scrolls over time. The table is a small grid of cells, and each cell holds two values, called red and green here. They are not colours. The red value pushes the texture sideways (along u, its across direction), and the green value pushes it up or down (along v, its height direction). The PVR blends the picture between the corners, so a strip with enough corners along the motion shows a crawl or a ripple. Fade the push to nothing at the ends, and those ends stay where they are. Use it where the original art came with a distortion map (a picture that says how far to push each point) that the PVR cannot read itself.

## Try this first

1. **The table.** A 64 x 16 table of byte pairs (one byte red, one byte green, for each cell) takes 2 KB. That is the example size in the README. Any width and height from 1 to `SH4DER_UVWARP_SIDE_MAX` (256) works.
2. **The weight.** From 0 to 1 for each corner (vertex). Fade it to 0 at the mesh's ends. The header gives no value for the middle, so set it by eye.
3. **The scroll.** `su` and `sv` set the scroll speed, in table units per second. One table unit is the table's whole width for `su`, and its whole height for `sv`. The table repeats after each unit. The header gives no value. Set the crawl speed on the real mesh.
4. **The time.** Wrap it to the scroll's period now and then, as the plain form needs (see Pitfalls). The scroll's period is the time after which the scroll has moved by one whole table unit, so each lookup comes out the same again. For a scroll that uses only `su`, that is 1 divided by the size of `su` (ignoring its sign), in seconds. The plain form, `sh4der_uvwarp_offset`, is the one-call form: it does its set-up on every call. The prepared form, for a mesh, is `sh4der_uvwarp_prepare` once and then `sh4der_uvwarp_offset_p` for each corner, and it does not need the wrap.
5. **Limits.** Keep u and v below `SH4DER_UVWARP_UV_MAX` (8388608.0, which is 2^23).

Choosing an effect: [What do you want?](../start-here/what-do-you-want.md). Surfaces and materials: [Surfaces and materials](../start-here/genre-surfaces-and-materials.md). Header: [sh4der_uvwarp.h](../../include/sh4der_uvwarp.h).

## What it does

For each corner (vertex), the offset is `weight x table(u + su x t, v + sv x t)`, where `t` is the time:

- The table is read with bilinear filtering (a blend of the four nearest cells), and both axes wrap round, so the table repeats across the surface.
- Each channel runs from 0 to 1 and is never negative, so the push is never negative. Nothing re-centres it, so the picture drifts in the direction the table pushes it.
- The weight runs from 0 to 1. Values past either end are clamped (cut back) to the range, and a weight that is not a number counts as 0.
- The corner's texture coordinate becomes (u + du, v + dv).
- Input out of range, or a bad table, gives an offset of 0, 0.

The header holds maths only. It sends no vertices, and it does its maths with the SH4ZAM maths library. The table is read one byte at a time, so the table can start at any memory alignment (the address boundary it sits on). `test/uvwarp_test.c` checks the calls on a computer.

## When to use it

- **Yes:** a mesh with enough corners along the motion: an electric arc, a flag or banner, a water strip. The PVR blends the corners' texture coordinates across each triangle, so the ripple needs corners where it changes.
- **No:** a surface made of one large triangle. The PVR can only blend between its corners.
- **No:** a distortion that must change from pixel to pixel. This works on corners only.

## How to add it

### At load

1. Make the table. A `sh4der_uvwarp_t` holds `rg`, a pointer to w x h pairs of bytes (red, then green, row by row), plus `w` and `h`, each from 1 to 256. Fill `rg` from your distortion map with a box filter: average the source pixels that fall inside each table cell, and store the two channels as the two bytes. Your own code does this shrinking (downsampling). The library has no tool for it.
2. Keep `rg` in memory for as long as the effect runs.

### Each frame

3. Call `sh4der_uvwarp_prepare(&prep, &table, su, sv, time)` once for the mesh. It returns 0 when the table or the scroll cannot be used. In that case every offset is 0, 0.
4. For each corner, with its weight, call `sh4der_uvwarp_offset_p(&prep, u, v, weight, &du, &dv)`. Send the corner with the texture coordinate (u + du, v + dv).
5. A mesh whose inputs were checked once can call `sh4der_uvwarp_offset_pn` instead. It skips the checks on each corner. The caller then promises that `sh4der_uvwarp_prepare` returned 1, that u and v are finite numbers (not infinity or NaN) from -32 up to 2^23 - 34, and that the weight is from 0 to 1. Outside those conditions the call can read outside the table.

### For a single vertex

`sh4der_uvwarp_offset(&table, u, v, su, sv, time, weight, &du, &dv)` does the work of `sh4der_uvwarp_prepare` on every call. Wrap `time` to the scroll's period, because the plain form loses precision as time grows.

`sh4der_uvwarp_sample(&table, u, v, &r, &g)` reads the table at one point. `r` and `g` come back from 0 to 1.

### Code sketch

```c
#include "sh4der_uvwarp.h"

#define SIDE_W 64
#define SIDE_H 16

static uint8_t rg[SIDE_W * SIDE_H * 2];       /* (red, green) byte pairs, row by row: fill at load */
static const sh4der_uvwarp_t table = { rg, SIDE_W, SIDE_H };

/* uv_in: the mesh's own coordinates. weight: 0 at the ends, up to 1 in the middle.
   uv_out receives the warped coordinates. su, sv: the scroll, in table units per second. time: seconds. */
void warp_strip(const float (*uv_in)[2], const float *weight, float (*uv_out)[2], unsigned n,
                float su, float sv, float time) {
    sh4der_uvwarp_prep_t prep;
    unsigned i;

    sh4der_uvwarp_prepare(&prep, &table, su, sv, time);   /* if this returns 0, every offset below is 0, 0 */
    for (i = 0; i < n; i++) {
        float du, dv;
        sh4der_uvwarp_offset_p(&prep, uv_in[i][0], uv_in[i][1], weight[i], &du, &dv);
        uv_out[i][0] = uv_in[i][0] + du;
        uv_out[i][1] = uv_in[i][1] + dv;
    }
}
```

## Settings that matter

| Name | Default | What it does |
|---|---|---|
| `SH4DER_UVWARP_SIDE_MAX` | 256 | The largest width or height a table can have. Sides run from 1 up to this. A 256 x 256 table takes 128 KB. |
| `SH4DER_UVWARP_UV_MAX` | 8388608.0 (2^23) | A texture coordinate at or past this gives an offset of 0, 0. |
| Table size | 64 x 16 (2 KB) | The README's example. The header gives no recommended size. |
| Weight | yours, 0 to 1 | Fade it to 0 at the mesh's ends. |
| `su`, `sv` | yours | The scroll, in table units per second. |

Precision: the offset the plain form gives is never off by more than a thousandth (0.001) of the table's full span, the gap between the smallest and the largest offset a table byte can give, while the sum u + su x t is below 2^23 / (w x 256). For a 64-wide table, that limit is 512. Past the limit the offset drifts from its correct value. The plain form takes the fraction of the sum from a floating-point number, and the gaps between the numbers such a number can hold double each time the sum doubles, so the fraction gets coarser. The drift is about 0.01 of the table's full span at a sum of 2^10, about 0.08 at 2^13 and about 0.36 at 2^16, on a 64-wide table. The prepared form (`sh4der_uvwarp_prepare` and `sh4der_uvwarp_offset_p`) first splits the scroll's whole-number part off, and it stays within 0.001 for any time that `sh4der_uvwarp_prepare` accepts.

Memory: the table takes 2 KB for 64 x 16. It uses no video memory.

## Pitfalls

- **Wrap the time.** The plain `sh4der_uvwarp_offset` loses precision as time grows. Wrap `time` back to the scroll's period now and then. The prepared form does not need this.
- **Fade the ends.** A weight above 0 at a mesh's end slides that end off the point it is fixed to.
- **Corners.** The PVR blends the warped coordinates in a straight line between corners. A strip with only three corners gives a coarse ripple.
- **Valid range.** Coordinates must be finite (not infinity or NaN) and below 2^23. The prepared form takes u and v from -32 upward. Outside that range, or with a bad table, the call gives 0, 0 without any warning. If a warp does nothing, check the table with `sh4der_uvwarp_ok`.
- **One-way push.** The push is never negative. Build the table so the picture drifts the way you want.

## Related

- [Screen warp [warp]](warp.md): the route that warps the picture pixel by pixel, through a frame texture.
- [Water waves [water]](water.md) and [Light through thin parts [sss]](sss.md): other surfaces that move or glow along a mesh.
- [Surfaces and materials guide](../start-here/genre-surfaces-and-materials.md).
