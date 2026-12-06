---
title: "Screen warp [warp]: shockwaves, heat haze and wobble on the finished picture, and how to add them"
tags: [effect, warp, post]
updated: 2026-12-06
sources: [include/sh4der_warp.h, src/sh4der_warp.c, README.md "The warp effect", README.md "Warp tuning"]
---
# Screen warp [warp]: shockwaves, heat haze and wobble on the finished picture, and how to add them

**What you will learn:** how to bend a finished picture with a shockwave ring, a heat-haze column, an underwater wobble, a speed blur or a pixel break, and which call each one takes.
**For:** a programmer adding an explosion's shockwave, haze over a fire, an underwater level or a boost blur.

> **In plain words.** The warp bends the picture after it has been drawn, the way heat, water or a blast bends what you see. A ring pushes outward like a shockwave. A column shimmers like haze over a fire. The whole screen can wobble as if it were under water, blur out from the middle like speed, or break into big square pixels. The picture is used as a texture (a picture laid onto a shape) and drawn through a grid of cells. The grid's points stay where they are on screen. Only the spot each point reads from the picture moves, and that is what bends the picture.

## Try this first

1. Grid: 20 x 15 cells for the coarse mesh (`SH4DER_WARP_GRID_X` 20, `SH4DER_WARP_GRID_Y` 15), or 40 x 30 for the fine one (`SH4DER_WARP_FINE_X` 40, `SH4DER_WARP_FINE_Y` 30).
2. Shockwave: the ring moves at `SH4DER_WARP_RING_SPEED` 180.0 pixels a second. Its band reaches `SH4DER_WARP_RING_WIDTH` 14.0 pixels from its middle, where the push stops. At full strength the largest push is `SH4DER_WARP_RING_AMP` 5.0 pixels, at the middle of the band. The push falls smoothly to nothing at the band's edge.
3. Heat haze: the sideways wave is `SH4DER_WARP_HAZE_AMP` 1.5 pixels in size, and `SH4DER_WARP_HAZE_PERIOD` 24.0 pixels long. It climbs at `SH4DER_WARP_HAZE_RISE` 40.0 pixels a second.
4. Wobble: the sideways wave is `SH4DER_WARP_WOBBLE_AMP` 1.2 pixels in size, and `SH4DER_WARP_WOBBLE_PERIOD` 96.0 pixels long. It takes `SH4DER_WARP_WOBBLE_TURN` 4.0 seconds to move on by one wave length.
5. Speed blur: up to `SH4DER_WARP_BLUR_COPIES` 4 copies. At full strength, the outermost copy is zoomed by `SH4DER_WARP_BLUR_ZOOM` 0.06.
6. Pixels: each block is `SH4DER_WARP_PIXEL_CELL` 16 pixels across, which divides the 320 x 240 picture exactly.

Header: [include/sh4der_warp.h](../../include/sh4der_warp.h). Source: [src/sh4der_warp.c](../../src/sh4der_warp.c). Guide: [Genre guide: camera and screen](../start-here/genre-camera-and-screen.md), entry "Screen warp [warp]".

## What it does

The picture is a 512 x 256 RGB565 texture (16 bits a pixel). The 320 x 240 picture sits in its top-left corner. Its size is set by `SH4DER_WARP_FRAME_W` and `SH4DER_WARP_FRAME_H`.

- **Mesh warp** (`sh4der_warp_draw_mesh`) draws the picture over a grid of cells. Each vertex (a corner point of a cell) keeps its place on screen. The spot in the picture that it reads from is moved by the total of all the sources. A source is one of three kinds:
  - **Ring** (`SH4DER_WARP_RING`): a shockwave that pushes outward from a point. The band grows outward at the ring speed. The push is worked out for each vertex.
  - **Haze** (`SH4DER_WARP_HAZE`): a sideways wave inside a rectangle with soft edges. The wave climbs as it ages.
  - **Wobble** (`SH4DER_WARP_WOBBLE`): a sideways wave over the whole frame. It moves on as it ages.
  Reads that would fall past the picture's edge are clamped, which means they are held at the edge. So the edge repeats, and no black is pulled in.
- **Speed blur** (`sh4der_warp_draw_blur`): several copies of the picture, each zoomed about a centre point. The copies' weights add up to full brightness.
- **Pixelate** (`sh4der_warp_draw_pixel`): each 16 x 16 block of the picture is drawn as one flat colour. That colour is the colour of the texel (a texture pixel) at the block's centre.
- **Dither** (`sh4der_warp_draw_dither`): a 4 x 4 ordered pattern multiplied over the picture. It looks like a fine screen door. It does not reduce the number of colours.

A warp frame (`sh4der_warp_frame_t`) holds up to four sources, and their pushes add up. The maths for the read positions, the blur scales and the weights is in the header. The source file only builds the PVR's headers and vertices (the settings and corner points the PVR draws from).

## When to use it

- **Shockwave**: a ring from an explosion's point.
- **Haze**: a column over a fire, an exhaust or a hot road.
- **Wobble**: a whole underwater level.
- **Speed blur**: a boost or a fast move, out from the middle. For a blur that uses the picture already on screen, see [Motion blur [trail]](trail.md).
- **Pixel break**: a retro wipe between scenes.

## How to add it

What you need first: SH4ZAM (the maths library) linked into your build, a KallistiOS build with PVR graphics support, and the picture in a 512 x 256 texture.

**The library does not fill that texture.** The warp only draws it. You can put a picture into it with `pvr_txr_load`, from RAM. Or you can draw your world into it with a render-to-texture route (drawing into a texture instead of the screen). [Colour fringe [ca]](ca.md) uses one. Its frame textures are 512 x 256 for a half-size frame (320 x 240), and 1024 x 512 for a full one (640 x 480). They are set by `sh4der_ca_size` in `include/sh4der_ca.h`. The half-size one is the same 512 x 256 shape this warp reads.

### At load

1. `pvr_mem_malloc(SH4DER_WARP_TEX_W * SH4DER_WARP_TEX_H * 2)` takes the video memory for the picture's texture. That is 256 KB, at 2 bytes for each pixel.
2. For the dither, `sh4der_warp_dither_tile(tile)` fills 64 `uint16_t` values. They make an 8 x 8 tile in ARGB4444 colour, already in the PVR's twiddled order (the scrambled pixel layout the PVR reads). Load it with `pvr_txr_load(tile, dither_tex, 128)`.
3. `pvr_txr_set_stride(SH4DER_WARP_FRAME_W)`: the warp's texture is drawn with the stride flag (`PVR_TXRFMT_X32_STRIDE`). The stride is the number of pixels from the start of one row to the start of the next. The stride register must hold the picture's width, 320.

### Each frame

1. Put the picture into the texture, by your own route (see above).
2. In the opaque list (the PVR's list for solid things), call `sh4der_warp_draw_mesh(tex, &frame, nx, ny, sx, sy, z, argb)`, or `sh4der_warp_draw_pixel(tex, sx, sy, z)`. The mesh's grid must be 1 to 40 cells across and 1 to 30 down.
3. In the translucent list (the list for see-through things), after the opaque draws, call `sh4der_warp_draw_dither(dither_tex, sx, sy, z)`.
4. For the speed blur, call `sh4der_warp_draw_blur(tex, k, strength, cx, cy, sx, sy, z)`. Here k is the number of copies, from 1 up to `SH4DER_WARP_BLUR_COPIES`. Copy 0 is opaque, so it goes in the opaque list. Copies 1 to k - 1 are added in the translucent list. Copy number n (copy 1 is the first of them) is drawn at `z` plus 0.25 times n. Here `z` is the layer's depth value, where a larger value is nearer the camera (see 1/w in the [glossary](../glossary.md)). The warp sets its depth test to always pass, so `z` does not hide one copy behind another. One call sends both kinds, so open both lists to match.
5. End the scene with `sh4der_pvrx_scene_finish()` if the wait hook is on. The wait hook is a switch in the pvrx layer, which is the library's extra code over the PVR driver ([PVR extras [pvrx]](pvrx.md)). It is turned on with `sh4der_pvrx_wait_hook(1)` after `pvr_init`, and it makes a program's wait for the PVR wake as soon as the drawing is done. While it is on, each scene must end through this call, so that the scene is counted.

Frame pixels are the pixels of the 320 x 240 picture before it is scaled. `sx` and `sy` scale frame pixels to screen pixels. Using 2.0 for both takes the 320 x 240 picture to a 640 x 480 screen.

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

/* A shockwave from (cx, cy). age: seconds since it began. strength: 0 to 1, set by your own fade. */
void warp_ring(float cx, float cy, float age, float strength) {
    warp.n = 1;
    warp.src[0].kind = SH4DER_WARP_RING;
    warp.src[0].cx = cx;
    warp.src[0].cy = cy;
    warp.src[0].age = age;
    warp.src[0].strength = strength;
}

/* Call this once the picture is in frame_tex, inside the frame's scene. */
void warp_draw(void) {
    pvr_list_begin(PVR_LIST_OP_POLY);
    sh4der_warp_draw_mesh(frame_tex, &warp, SH4DER_WARP_GRID_X, SH4DER_WARP_GRID_Y, 2.0f, 2.0f, 1.0f, 0xffffffffu);
    pvr_list_finish();
}
```

## Settings that matter

The values come from the README's "Warp tuning" table and the header's `#define` lines.

| Macro | Default | What it does |
| --- | --- | --- |
| `SH4DER_WARP_FRAME_W` / `_H` | 320 / 240 | The picture's size, in frame pixels |
| `SH4DER_WARP_TEX_W` / `_H` | 512 / 256 | The texture's size. The picture is its top-left corner. |
| `SH4DER_WARP_SOURCES` | 4 | Warp sources a frame can hold. Sources beyond this number are not read. |
| `SH4DER_WARP_GRID_X` / `_Y` | 20 / 15 | Coarse grid: cells across and down (16 pixels for each cell) |
| `SH4DER_WARP_FINE_X` / `_Y` | 40 / 30 | Fine grid: cells across and down (8 pixels for each cell). The largest grid the mesh draw takes. |
| `SH4DER_WARP_RING_SPEED` | 180.0 | Ring speed, in frame pixels a second |
| `SH4DER_WARP_RING_WIDTH` | 14.0 | Ring band: pixels from its middle to where the push stops |
| `SH4DER_WARP_RING_AMP` | 5.0 | Ring push at full strength, in pixels |
| `SH4DER_WARP_HAZE_AMP` | 1.5 | Haze sideways wave size, in pixels |
| `SH4DER_WARP_HAZE_PERIOD` | 24.0 | Haze wave length, in pixels |
| `SH4DER_WARP_HAZE_RISE` | 40.0 | Haze climb, in pixels a second |
| `SH4DER_WARP_HAZE_EDGE` | 16.0 | Haze column's soft edge, in pixels |
| `SH4DER_WARP_WOBBLE_AMP` | 1.2 | Wobble size, in pixels |
| `SH4DER_WARP_WOBBLE_PERIOD` | 96.0 | Wobble wave length, in pixels |
| `SH4DER_WARP_WOBBLE_TURN` | 4.0 | Seconds for the wobble to move one wave length on |
| `SH4DER_WARP_BLUR_COPIES` | 4 | Blur copies, at most |
| `SH4DER_WARP_BLUR_ZOOM` | 0.06 | The outer copy's zoom at full strength (1 plus this) |
| `SH4DER_WARP_PIXEL_CELL` | 16 | Pixelate block, in frame pixels. It must divide 320 and 240. |
| `SH4DER_WARP_DITHER` | 0.25 | The dither's darkest share at full strength |

Set in `src/sh4der_warp.c`, not in the header:

| Macro | Default | What it does |
| --- | --- | --- |
| `SH4DER_WARP_MESH_SEND_PRIM` | 1 | Mesh vertices go to the PVR one at a time with `pvr_prim`. 0 sends each row as one run through the store queue (the SH-4's fast write buffer). |
| `SH4DER_WARP_PIXEL_SEND_PRIM` | 0 | The pixel pass goes in store-queue runs. 1 sends one vertex at a time. |
| `SH4DER_WARP_SEND_PRIM` | not set | When defined, it sets both of the two above. |

## Pitfalls

- **Which list each call goes in.** The mesh and the pixel pass go in the opaque list. The dither goes in the translucent list, after them.
- **Only the picture moves.** The grid's points stay put. A read that would fall past the picture's edge is held at the edge, so the edge repeats and no black is pulled in.
- **Grid size.** The mesh draw takes 1 to 40 cells across and 1 to 30 down. A bigger grid draws nothing.
- **Sources add together.** At most four. Two rings, or a ring and a wobble, stack on top of each other.
- **You set the strength.** The ring, haze and wobble strengths run from 0 to 1, and they do not fade by themselves. Your program has to make the fade in and out (an envelope, the curve that shapes a strength over time). Age is in seconds from when the effect began.
- **Dither is not a palette.** It multiplies the picture by a 4 x 4 pattern, which shows as a fine screen door.
- **Texture size.** The spot each vertex reads from (its read position) is turned into a texture coordinate with the full 512 x 256 texture's size. The reads are then held inside the 320 x 240 picture, so write the picture into the top-left 320 x 240 corner.
- **Stride.** Set the texture stride once, to 320, before the draws.
- **Send method.** The defaults suit the grid and cell sizes that ship with the library. If you change the grid or the cell size, try both send methods on a Dreamcast, and keep the faster one.

## Related

- [Colour fringe (ca)](ca.md): the frame texture, and the render-to-texture route that a warp needs.
- [Motion blur [trail]](trail.md): a blur from the picture already on screen.
- [Store-queue vertex submit [sqsend]](../methods/sq-vertex-submit.md): what the store-queue runs are, and when they help.
- [Genre guide: camera and screen](../start-here/genre-camera-and-screen.md), [What do you want to make?](../start-here/what-do-you-want.md).
