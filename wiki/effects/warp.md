---
title: "Screen warp [warp]: shockwaves, heat haze and wobble on the finished picture, and how to add them"
tags: [effect, warp, post]
updated: 2026-12-06
sources: [include/sh4der_warp.h, src/sh4der_warp.c, README.md "The warp effect", README.md "Warp tuning"]
---
# Screen warp [warp]: shockwaves, heat haze and wobble on the finished picture, and how to add them

**What you will learn:** how to bend a finished picture with a shockwave ring, a heat-haze column, an underwater wobble, a speed blur or a pixel break, and which call each one takes.
**For:** a programmer adding an explosion's shockwave, haze over a fire, an underwater level or a boost blur.

> **In plain words.** The warp bends the picture after it has been drawn, the way heat, water or a blast bends what you see. A ring pushes outward like a shockwave. A column shimmers like haze over a fire. The whole screen can wobble as if it were under water, blur out from the middle like speed, or break into big square pixels. The picture is used as a texture and drawn through a grid. The grid's points stay where they are on screen; only the spot each one reads from the picture moves, so the picture bends.

## Try this first

1. Grid: 20 x 15 cells for the coarse mesh (`SH4DER_WARP_GRID_X` 20, `SH4DER_WARP_GRID_Y` 15), or 40 x 30 for the fine one (`SH4DER_WARP_FINE_X` 40, `SH4DER_WARP_FINE_Y` 30).
2. Shockwave: `SH4DER_WARP_RING_SPEED` 180.0 pixels a second, `SH4DER_WARP_RING_WIDTH` 14.0 pixels, `SH4DER_WARP_RING_AMP` 5.0 pixels at full strength.
3. Heat haze: `SH4DER_WARP_HAZE_AMP` 1.5, `SH4DER_WARP_HAZE_PERIOD` 24.0 and `SH4DER_WARP_HAZE_RISE` 40.0.
4. Wobble: `SH4DER_WARP_WOBBLE_AMP` 1.2, `SH4DER_WARP_WOBBLE_PERIOD` 96.0 and `SH4DER_WARP_WOBBLE_TURN` 4.0 seconds.
5. Speed blur: at most `SH4DER_WARP_BLUR_COPIES` 4 copies, the outer one zoomed by `SH4DER_WARP_BLUR_ZOOM` 0.06 at full strength.
6. Pixels: `SH4DER_WARP_PIXEL_CELL` 16, which divides the 320 x 240 picture exactly.

Header: [include/sh4der_warp.h](../../include/sh4der_warp.h). Source: [src/sh4der_warp.c](../../src/sh4der_warp.c). Guide: [Genre guide: camera and screen](../start-here/genre-camera-and-screen.md), entry "Screen warp [warp]".

## What it does

The picture is a 512 x 256 RGB565 texture. The 320 x 240 picture sits in its top-left corner (`SH4DER_WARP_FRAME_W`, `SH4DER_WARP_FRAME_H`).

- **Mesh warp** (`sh4der_warp_draw_mesh`): a grid of cells. Each vertex keeps its place on screen, but its texture sample is moved by the sum of the sources. A source is one of three kinds:
  - **Ring** (`SH4DER_WARP_RING`): a shockwave that pushes outward from a point. The band expands at the ring speed. Its push is worked out per vertex.
  - **Haze** (`SH4DER_WARP_HAZE`): a sideways wave inside a soft-edged rectangle. The wave climbs with age.
  - **Wobble** (`SH4DER_WARP_WOBBLE`): a sideways wave over the whole frame, moving on with age.
  Samples are clamped to the frame's edges, so the edge repeats and no black is pulled in.
- **Speed blur** (`sh4der_warp_draw_blur`): copies of the picture, each zoomed about a centre point. The weights add up to full brightness.
- **Pixelate** (`sh4der_warp_draw_pixel`): each 16 x 16 block is drawn flat in the colour of its centre texel.
- **Dither** (`sh4der_warp_draw_dither`): a 4 x 4 ordered pattern multiplied over the picture. It is a screen door, not a reduced palette.

A warp frame holds up to four sources (`sh4der_warp_frame_t`). They add up. The maths for the sample positions, the blur scales and the weights is in the header. The source file only builds the PVR headers and vertices.

## When to use it

- **Shockwave**: a ring from an explosion's point.
- **Haze**: a column over a fire, an exhaust or a hot road.
- **Wobble**: a whole underwater level.
- **Speed blur**: a boost or a fast move, out from the middle. For a blur that uses the picture already on screen, see [Motion blur [trail]](trail.md).
- **Pixel break**: a retro wipe between scenes.

## How to add it

What you need first: SH4ZAM linked, a KallistiOS build with the PVR, and the picture in a 512 x 256 texture.

**The library does not fill that texture.** The warp only draws it. Put a picture into it with `pvr_txr_load` from RAM, or draw your world into it with a render-to-texture route. [Colour fringe [ca]](ca.md) has one: its frame textures are 512 x 256 for a half-size frame (320 x 240) and 1024 x 512 for a full one (640 x 480), from `sh4der_ca_size` in `include/sh4der_ca.h`. The half-size one is the same 512 x 256 shape this warp reads.

### At load

1. `pvr_mem_malloc(SH4DER_WARP_TEX_W * SH4DER_WARP_TEX_H * 2)` gives the picture's texture: 256 KB of video memory.
2. For the dither pass, `sh4der_warp_dither_tile(tile)` fills 64 `uint16_t` values (an 8 x 8 ARGB4444 tile, already twiddled). Load it with `pvr_txr_load(tile, dither_tex, 128)`.
3. `pvr_txr_set_stride(SH4DER_WARP_FRAME_W)`: the warp's texture is drawn with the stride flag (`PVR_TXRFMT_X32_STRIDE`), so the stride register must hold the picture's width, 320.

### Each frame

1. Put the picture into the texture (your own route, see above).
2. In the opaque list: `sh4der_warp_draw_mesh(tex, &frame, nx, ny, sx, sy, z, argb)`, or `sh4der_warp_draw_pixel(tex, sx, sy, z)`. The mesh's grid must be 1 to 40 cells across and 1 to 30 down.
3. In the translucent list, after the opaque draws: `sh4der_warp_draw_dither(dither_tex, sx, sy, z)`.
4. For the blur: `sh4der_warp_draw_blur(tex, k, strength, cx, cy, sx, sy, z)`, with k from 1 to `SH4DER_WARP_BLUR_COPIES`. Copy 0 is opaque (opaque list); copies 1 to k - 1 are added (translucent list), each at z + 0.25 x its index. One call sends both, so open your lists to match.
5. End the scene with `sh4der_pvrx_scene_finish()` if the pvrx wait is on.

`sx` and `sy` turn frame pixels into screen pixels: 2.0 for both takes the 320 x 240 picture to a 640 x 480 screen.

### Code sketch

```c
#include <kos.h>
#include "sh4der_warp.h"

static pvr_ptr_t frame_tex, dither_tex;
static sh4der_warp_frame_t warp;

void warp_setup(void) {                                  /* after pvr_init */
    uint16_t tile[64];

    frame_tex = pvr_mem_malloc(SH4DER_WARP_TEX_W * SH4DER_WARP_TEX_H * 2);
    dither_tex = pvr_mem_malloc(sizeof tile);
    sh4der_warp_dither_tile(tile);
    pvr_txr_load(tile, dither_tex, sizeof tile);
    pvr_txr_set_stride(SH4DER_WARP_FRAME_W);
}

/* A shockwave from (cx, cy). age: seconds since it began. strength: 0..1, your fade. */
void warp_ring(float cx, float cy, float age, float strength) {
    warp.n = 1;
    warp.src[0].kind = SH4DER_WARP_RING;
    warp.src[0].cx = cx;
    warp.src[0].cy = cy;
    warp.src[0].age = age;
    warp.src[0].strength = strength;
}

/* Call once the picture is in frame_tex, inside the frame's scene. */
void warp_draw(void) {
    pvr_list_begin(PVR_LIST_OP_POLY);
    sh4der_warp_draw_mesh(frame_tex, &warp, SH4DER_WARP_GRID_X, SH4DER_WARP_GRID_Y, 2.0f, 2.0f, 1.0f, 0xffffffffu);
    pvr_list_finish();
}
```

## Settings that matter

From the README "Warp tuning" table and the header's `#define`s.

| Macro | Default | What it does |
| --- | --- | --- |
| `SH4DER_WARP_FRAME_W` / `_H` | 320 / 240 | The picture's size, in frame pixels |
| `SH4DER_WARP_TEX_W` / `_H` | 512 / 256 | The texture's size. The picture is its top-left corner. |
| `SH4DER_WARP_SOURCES` | 4 | Warp sources a frame holds. Any beyond this are not read. |
| `SH4DER_WARP_GRID_X` / `_Y` | 20 / 15 | Coarse grid, cells across and down (16 pixels a cell) |
| `SH4DER_WARP_FINE_X` / `_Y` | 40 / 30 | Fine grid, cells across and down (8 pixels a cell). The largest grid the mesh draw takes. |
| `SH4DER_WARP_RING_SPEED` | 180.0 | Ring speed, frame pixels a second |
| `SH4DER_WARP_RING_WIDTH` | 14.0 | Ring band: pixels from its middle to no push |
| `SH4DER_WARP_RING_AMP` | 5.0 | Ring push at full strength, pixels |
| `SH4DER_WARP_HAZE_AMP` | 1.5 | Haze sideways wave, pixels |
| `SH4DER_WARP_HAZE_PERIOD` | 24.0 | Haze wave length, pixels |
| `SH4DER_WARP_HAZE_RISE` | 40.0 | Haze climb, pixels a second |
| `SH4DER_WARP_HAZE_EDGE` | 16.0 | Haze column's soft edge, pixels |
| `SH4DER_WARP_WOBBLE_AMP` | 1.2 | Wobble, pixels |
| `SH4DER_WARP_WOBBLE_PERIOD` | 96.0 | Wobble wave length, pixels |
| `SH4DER_WARP_WOBBLE_TURN` | 4.0 | Seconds for the wobble to move one wave length on |
| `SH4DER_WARP_BLUR_COPIES` | 4 | Blur copies, at most |
| `SH4DER_WARP_BLUR_ZOOM` | 0.06 | The outer copy's zoom at full strength (1 plus this) |
| `SH4DER_WARP_PIXEL_CELL` | 16 | Pixelate block, frame pixels. It must divide 320 and 240. |
| `SH4DER_WARP_DITHER` | 0.25 | The dither's darkest share at full strength |

Set in `src/sh4der_warp.c` (not in the header):

| Macro | Default | What it does |
| --- | --- | --- |
| `SH4DER_WARP_MESH_SEND_PRIM` | 1 | Mesh vertices go to the PVR one at a time with `pvr_prim`. 0 sends each row in one store-queue run. |
| `SH4DER_WARP_PIXEL_SEND_PRIM` | 0 | The pixel pass goes in store-queue runs. 1 sends one vertex at a time. |
| `SH4DER_WARP_SEND_PRIM` | not set | When defined, it sets both of the two above. |

## Pitfalls

- **The list of each call.** The mesh and the pixel pass go in the opaque list. The dither goes in the translucent list, after them.
- **Only the texture sample moves.** The grid's points stay put. The samples clamp at the frame's edge.
- **Grid size.** The mesh draw takes 1 to 40 cells across and 1 to 30 down. A bigger grid draws nothing.
- **Sources add up.** At most four. Two rings, or a ring and a wobble, stack.
- **Strength is your envelope.** The ring, haze and wobble strengths run from 0 to 1 and do not fade by themselves. Age is in seconds from when the effect began.
- **Dither is not a palette.** It multiplies the picture by a 4 x 4 pattern, which shows as a fine screen door.
- **Texture size.** Sample positions use the 512 x 256 texture. Only the top-left 320 x 240 holds the picture, so write the picture there.
- **Stride.** Set the texture stride once, to 320, before the draws.
- **Send method.** The defaults suit the shipped grid and cell sizes. If you change the grid or the cell size, try both send methods on your console and keep the faster.

## Related

- [Colour fringe (ca)](ca.md): the frame texture, and the render to a texture that a warp needs.
- [Motion blur [trail]](trail.md): a blur from the picture already on screen.
- [Store-queue vertex submit [sqsend]](../methods/sq-vertex-submit.md): what the store-queue runs are, and when they help.
- [Genre guide: camera and screen](../start-here/genre-camera-and-screen.md), [What do you want to make?](../start-here/what-do-you-want.md).
