---
title: "Texture ripple [uvwarp]: how to crawl a texture coordinate per vertex"
tags: [effect, uvwarp]
updated: 2026-12-06
sources: [include/sh4der_uvwarp.h, README.md "The uvwarp effect (per-vertex texture offset)", test/uvwarp_test.c]
---
# Texture ripple [uvwarp]: how to crawl a texture coordinate per vertex

**What you will learn:** how to make the small table, how each vertex's texture coordinate is pushed, which call to use in a mesh loop, and the limits that keep the offset correct.
**For:** a programmer who wants a crawling arc, a rippling banner or a shimmering water strip: a distortion the PVR cannot read per pixel.

> **In plain words.** The PVR cannot move a texture per pixel, but it can move where each corner of a mesh looks in its picture. This effect pushes each corner's texture coordinate by a small two-channel table that scrolls over time. The PVR blends between the corners, so a strip with enough corners along the motion shows a crawl or a ripple. Fade the push to nothing at the ends and they stay put. Use it where the original art had a distortion map that the PVR cannot read.

## Try this first

1. The table: a 64 x 16 table of byte pairs (red and green) is 2 KB. That is the README's example size. Any width and height from 1 to `SH4DER_UVWARP_SIDE_MAX` (256) works.
2. The weight: 0 to 1 for each vertex. Fade it to 0 at the mesh's ends. The header gives no value for the middle, so set it by eye.
3. The scroll: `su` and `sv`, in table units a second. The header gives no value. Set the crawl speed on the real mesh.
4. The time: wrap it to the scroll's period now and then, as the plain form needs (see Pitfalls).
5. Keep u and v under `SH4DER_UVWARP_UV_MAX` (8388608.0, which is 2^23).

Choosing an effect: [What do you want?](../start-here/what-do-you-want.md). Surfaces and materials: [Surfaces and materials](../start-here/genre-surfaces-and-materials.md). Header: [sh4der_uvwarp.h](../../include/sh4der_uvwarp.h).

## What it does

For each vertex, the offset is `weight x table(u + su x t, v + sv x t)`:

- The table is read bilinearly, and both axes wrap, so the table tiles.
- Each channel is 0 to 1, and unsigned. The push is never negative. Nothing re-centres it, so the picture drifts the way the table pushes it.
- The weight is 0 to 1. It is clamped, and a weight that is not a number counts as 0.
- The vertex's texture coordinate becomes (u + du, v + dv).
- Out-of-range input, or a bad table, gives an offset of 0, 0.

The header is maths only. It sends no vertices, and it uses SH4ZAM for its maths. The table is read one byte at a time, so any alignment works. `test/uvwarp_test.c` checks the calls on the host.

## When to use it

- **Yes:** a mesh with enough vertices along the motion: an electric arc, a flag or a banner, a water strip. The PVR blends the corners' texture coordinates across each triangle, so the ripple needs vertices where it changes.
- **No:** a surface made of one large triangle. The PVR can only blend between its corners.
- **No:** a distortion that must change from pixel to pixel. This moves vertices only.

## How to add it

### At load

1. Make the table. A `sh4der_uvwarp_t` has `rg`, a pointer to w x h pairs of bytes (red, then green, row by row), and `w` and `h` (1 to 256). Fill `rg` from your distortion map by a box filter: average the source pixels inside each table cell, and store two channels as the two bytes. The caller does the downsampling: the library has no tool for it.
2. Keep `rg` in memory for the whole effect.

### Each frame

3. Call `sh4der_uvwarp_prepare(&prep, &table, su, sv, time)` once for the mesh. It returns 0 when the table or the scroll cannot be used. Then every offset is 0, 0.
4. For each vertex, with its weight: `sh4der_uvwarp_offset_p(&prep, u, v, weight, &du, &dv)`. Send the vertex with the texture coordinate (u + du, v + dv).
5. A mesh whose inputs were checked once can call `sh4der_uvwarp_offset_pn` instead. It skips the per-vertex input checks. The caller then guarantees that `sh4der_uvwarp_prepare` returned 1, that u and v are finite and from -32 up to 2^23 - 34, and that the weight is 0 to 1. Outside those conditions the call can read outside the table.

### For a single vertex

`sh4der_uvwarp_offset(&table, u, v, su, sv, time, weight, &du, &dv)` does the prepare work on each call. Wrap `time` to the scroll's period, because the plain form loses precision as time grows.

`sh4der_uvwarp_sample(&table, u, v, &r, &g)` reads the table at one point. `r` and `g` come back from 0 to 1.

### Code sketch

```c
#include "sh4der_uvwarp.h"

#define SIDE_W 64
#define SIDE_H 16

static uint8_t rg[SIDE_W * SIDE_H * 2];       /* (R, G) byte pairs, row by row: fill at load */
static const sh4der_uvwarp_t table = { rg, SIDE_W, SIDE_H };

/* uv_in: the mesh's own coordinates. weight: 0 at the ends, up to 1 in the middle.
   uv_out receives the warped coordinates. su, sv: scroll in table units a second. time: seconds. */
void warp_strip(const float (*uv_in)[2], const float *weight, float (*uv_out)[2], unsigned n,
                float su, float sv, float time) {
    sh4der_uvwarp_prep_t prep;
    unsigned i;

    sh4der_uvwarp_prepare(&prep, &table, su, sv, time);   /* 0: every offset below is 0, 0 */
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
| `SH4DER_UVWARP_SIDE_MAX` | 256 | The largest table width or height. Sides run from 1 to this. A 256 x 256 table is 128 KB. |
| `SH4DER_UVWARP_UV_MAX` | 8388608.0 (2^23) | A coordinate at or past this gives 0, 0. |
| Table size | 64 x 16 (2 KB) | The README's example. The header gives no recommended size. |
| Weight | yours, 0 to 1 | Fade to 0 at the mesh's ends. |
| `su`, `sv` | yours | The scroll, in table units a second. |

Precision of the plain form: it stays within 0.001 of the table range while the sum u + su x t is below 2^23 / (w x 256). For a 64-wide table that is 512. The prepared form splits the scroll's whole part off first, and stays within 0.001 for any time that `prepare` accepts.

Memory: the table, 2 KB for 64 x 16. No video memory.

## Pitfalls

- **Wrap the time.** The plain `sh4der_uvwarp_offset` loses precision as the time grows. Wrap `time` to the scroll's period now and then. The prepared form does not need it.
- **Fade the ends.** A weight above 0 at a mesh end slides that end off its anchor.
- **Vertices.** The PVR interpolates the warped coordinates linearly between vertices. A strip with only three vertices gives a coarse ripple.
- **Domain.** Coordinates must be finite and under 2^23. The prepared form takes u and v from -32 upward. Outside the domain, or with a bad table, the call gives 0, 0 with no warning. If a warp does nothing, check the table with `sh4der_uvwarp_ok`.
- **One-way push.** The push is never negative. Build the table so the picture drifts the way you want.

## Related

- [Screen warp [warp]](warp.md): the per-pixel route, through a frame texture.
- [Water waves [water]](water.md) and [Light through thin parts [sss]](sss.md): other surfaces that move or glow along a mesh.
- [Surfaces and materials guide](../start-here/genre-surfaces-and-materials.md).
