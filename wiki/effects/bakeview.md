---
title: "Turning objects from pre-drawn views (baked views)"
tags: [effect, bakeview, texture, render-target, routine]
updated: 2026-12-07
sources: [include/sh4der_bakeview.h, test/bakeview_test.c, demo/pvrhacks/ph_craft.h, demo/pvrhacks/ph_s2.c, wiki/reference.md "The bakeview effect", wiki/research/pvr-fixed-function-hacks.md]
---
# Turning objects from pre-drawn views (baked views)

![Paper darts flying in a V over a checkered orange floor, each one turned from a set of pre-drawn views](../images/bakeview.png)

**What you will learn:** how to spin lots of small rigid objects (ships, crates, pickups) with almost no SH-4 work, by drawing each one from a set of pre-drawn angles (the code is in [`sh4der_bakeview.h`](../../include/sh4der_bakeview.h)); the calls in order; and what goes wrong when a step is off.
**For:** a programmer with ships, crates, pickups, debris or any crowd of small rigid models, whose corner transforms cost more SH-4 time than the frame has.

> **In plain words.** At load, the program works out where each corner of a model would be if it were seen from 144 directions (16 turns all the way round, by 9 tilts from straight down to straight up), and stores those places as bytes in textures. Each frame, for each object, it draws one thin quad per row of corners into a small hidden picture, with the texture coordinates set between the four stored directions nearest the object's real one. The chip's bilinear filter, which normally smooths a texture, blends the four stored places. Each pixel of the hidden picture is now one corner, turned. The program copies the picture back to RAM, and each corner's screen place is two look-ups in a table of 64 entries. In the PAPER SQUADRON scene of the PVR hacks disc, eight paper darts weave in a V this way.

**The point:** the SH-4 does almost none of the turning here. The PVR's filter does it, so the SH-4 time those corners would have taken is free for other work. The cost is the render target pass and its read-back, so whether the frame gets shorter depends on whether the SH-4 or the PVR is the bottleneck. The time freed grows with the number of corners. No timing has been measured.

## Try this first

These are the header's defaults (README "Bakeview tuning"):

| Setting | Value |
|---|---|
| `SH4DER_BAKEVIEW_YAW` | 16 stored turns |
| `SH4DER_BAKEVIEW_PITCH` | 9 stored tilts |
| `SH4DER_BAKEVIEW_SIDE` | 256 x 256 key textures, 8-bit palette, twiddled |
| Render target | 64 x 64, RGB565, dithering off |
| Object size on screen | under about 80 pixels in radius |

1. At load, bake the x, y and depth textures of the model (`sh4der_bakeview_bake_xyz`), and a light texture if you want shading (`sh4der_bakeview_bake_light`).
2. Each frame, send one quad per row of corners into the target, read the target back, and place each corner with `sh4der_bakeview_table`.
3. Draw the faces that face the eye with the corners you placed.

Header: [sh4der_bakeview.h](../../include/sh4der_bakeview.h). The test program is `test/bakeview_test.c`, run by `make test`. The client is the PAPER SQUADRON scene of the PVR hacks disc (`demo/pvrhacks/ph_s2.c`, the scene's model in `ph_craft.h`). Guide: [What do you want to make?](../start-here/what-do-you-want.md).

## What it does

| Step | Who does it | What happens |
|---|---|---|
| 1. Bake (once) | SH-4, at load | For each corner and each stored direction, the corner's x and y across the screen, and its depth, over the model's radius, as a byte (0 is -1, 255 is +1). One texture a coordinate. Each corner owns a small block of texels: the 16 turns along, plus a copy of the first so a blend wraps round, by the 9 tilts down. |
| 2. Aim | SH-4, each frame | The object's turn against the line from the eye to its centre, as a turn, a tilt and a roll (`sh4der_bakeview_los`, `_rel`, `_angles`). The turn and tilt pick the four nearest stored directions and how far between them the object is, in the filter's own 1/32 steps (`sh4der_bakeview_cell`). |
| 3. Blend | PVR | One quad per row of corners, one pixel tall, into the target (`sh4der_bakeview_row`, `_send_row`). Its texture coordinates step one block per pixel, so pixel p reads corner p's block, between the four nearest stored directions. The bilinear filter blends them. |
| 4. Read back | PVR DMA | The target comes back to RAM (`sh4der_pvrx_vram_download`). Pixel p's 6 green bits are corner p's blended code. |
| 5. Place | SH-4, each frame | Five tables of 64 entries per object (`sh4der_bakeview_table`): a corner's screen x is `xx[code_x] + xy[code_y]`, its y is `yx[code_x] + yy[code_y]`, its depth is one look-up. No multiply per corner. |

**The roll costs nothing per corner.** The stored views hold only the turn and the tilt. A roll (the turn about the line from the eye to the object) spins every finished corner about the object's centre in the plane facing the eye, so it needs no stored views of its own. `sh4der_bakeview_roll` turns the object's two screen slopes by the roll before the tables are built, and every corner lands rolled through the same two look-ups. A craft can bank into a turn or do a full barrel roll on the same textures.

## When to use it

- Many small rigid objects: a squadron, birds, fish, debris, coins, leaves.
- Objects that stay small on screen. The tables use one depth for the whole object, so a large object near the camera bends.
- Not for anything that bends (a character), not for the ground, and not for a single large model: its transform is cheap next to the pass and the read-back.

## How to add it

What you need: the model's corners about its centre and its radius, its faces, a 64 x 64 RGB565 render target, and the pvrx layer for the wait and the download ([PVR Extensions](pvrx.md)).

### At load

1. `sh4der_bakeview_layout(&lay, SH4DER_BAKEVIEW_YAW)`. `sh4der_bakeview_rows(&lay, corners)` says how many rows of blocks the corners take: each row is one quad, one pixel tall.
2. `sh4der_bakeview_bake_xyz(&lay, xyz, stride, corners, radius, tex_x, tex_y, tex_z)` into three 64 KB arrays. Pass NULL for a texture you do not want (z is only for the depth per corner).
3. Shading: `sh4der_bakeview_bake_light(&lay, normals, stride, faces, light, ambient, key, tex_l)`, one entry per face. The light keeps its direction against the line of sight, not the world.
4. Load each array with `pvr_txr_load`, call `sh4der_bakeview_palette(0)` (palette bank 0, a plain grey ramp), and compile one header per texture with `sh4der_bakeview_hdr`.
5. Read `PVR_HALF_OFFSET` once. Bit 0 set means a pixel samples at its middle: `sample` is 0.5. Bit 2 set means texel centres sit half a texel in: `half` is 0.5. KallistiOS sets both.

### Each frame

6. For each object: `sh4der_bakeview_los(eye, centre, up, b)`, `sh4der_bakeview_rel(b, turn, r)`, `sh4der_bakeview_angles(r, &yaw, &pitch, &roll)`, `sh4der_bakeview_cell(&lay, yaw, pitch, &cell)`, and `sh4der_bakeview_screen(&cam, centre, b, &X, &Y, &depth, jx, jy)` for its place and its slopes on screen. Then `sh4der_bakeview_roll(roll, jx, jy)` turns the slopes by the object's roll.
7. Turn dithering off with `vid_set_dithering(false)`, then begin a scene into the target: `pvr_scene_begin_rtt(target, 64, 64, 64)`.
8. In its opaque list, for each texture: its header once, then `sh4der_bakeview_row` and `sh4der_bakeview_send_row` for each row of every object, each at its own pixel row of the target.
9. End the scene through `sh4der_pvrx_scene_finish`, wait with `sh4der_pvrx_wait_idle`, then `sh4der_pvrx_vram_download(dst, target, 8192, SH4DER_PVRX_AREA_64, SH4DER_PVRX_END_POLL, SH4DER_PVRX_DMA_US)`.
10. For each object: `sh4der_bakeview_table(xx, X, jx[0] * radius, 0)`, `(xy, 0, jx[1] * radius, 0)`, `(yx, Y, jy[0] * radius, 0)`, `(yy, 0, jy[1] * radius, 0)`. Read each corner's codes with `sh4der_bakeview_g6_565`, and place it with two look-ups.
11. Drop each face that faces away (its signed area on screen), and draw the rest in the screen's opaque list.

### Code sketch

```c
#include "sh4der_bakeview.h"
#include "sh4der_pvrx.h"

static sh4der_bakeview_layout_t lay;
static pvr_poly_hdr_t hdr_key[3];
static uint16_t rb[64 * 64] __attribute__((aligned(32)));

void craft_pass(pvr_ptr_t target, const sh4der_bakeview_cell_t *cell, unsigned objects, unsigned rows, float sample, float half) {
    unsigned t, k, r;
    uint32_t sq;

    pvr_scene_begin_rtt(target, 64, 64, 64);
    pvr_list_begin(PVR_LIST_OP_POLY);
    for (t = 0; t < 3; t++) {                               /* x, y, depth */
        sq = ksma_sqsend_begin();                           /* the header goes in through the store queues */
        sq = ksma_sqsend_hdr(sq, &hdr_key[t]);
        ksma_sqsend_end(sq);
        for (k = 0; k < objects; k++)
            for (r = 0; r < rows; r++) {
                sh4der_bakeview_row_t q;

                sh4der_bakeview_row(&lay, &cell[k], r, 0.0f, (float)((t * objects + k) * rows + r), sample, half, &q);
                sh4der_bakeview_send_row(&q);
            }
    }
    pvr_list_finish();
    sh4der_pvrx_scene_finish();
    sh4der_pvrx_wait_idle();
    sh4der_pvrx_vram_download(rb, target, sizeof rb, SH4DER_PVRX_AREA_64, SH4DER_PVRX_END_POLL, SH4DER_PVRX_DMA_US);
}
```

Each row lands on its own pixel row here; the demo packs them in columns to use the target's width (`phc_slot_xy` in `demo/pvrhacks/ph_craft.h`).

## Settings

| Name | Value | What it does |
|---|---|---|
| `SH4DER_BAKEVIEW_SIDE` | `256u` | A key texture's side in texels: how many corners fit in one texture |
| `SH4DER_BAKEVIEW_YAW` | `16u` | Stored turns round a full circle; 8 is the coarse table, and its in-between views wobble more |
| `SH4DER_BAKEVIEW_PITCH` | `9u` | Stored tilts from straight down to straight up, both ends kept |
| `SH4DER_BAKEVIEW_STEPS` | `32u` | Weight steps between two texels in the PVR's bilinear filter; fixed by the chip |
| `SH4DER_BAKEVIEW_CODES` | `64u` | Codes one read-back gives: the 6 green bits of an RGB565 target; fixed by the chip |

The last argument of `sh4der_bakeview_table` and `sh4der_bakeview_value` (`drop`) ignores that many low bits of each code. Leave it at 0.

## Variants

| Variant | What changes |
|---|---|
| 8 stored turns | The same textures hold more corners per row; the objects wobble more between stored views. |
| Level against the camera | Leave out `sh4der_bakeview_roll` and rebuild the object's turn from its turn and tilt alone (the PAPER SQUADRON scene does). The object never banks, and what is drawn is exactly what the stored views hold. |
| The read-back used one frame late | The SH-4 does not wait for the target: it places this frame's corners from last frame's picture and last frame's tables, and the objects are drawn one frame behind. Keep both sets of tables. |
| No depth texture | One depth for the whole object, from `sh4der_bakeview_screen`. Fine for flat sprites of 3-D objects at a distance. |
| No light texture | Flat colours per face, or the object's own vertex colours. |

## What each mistake looks like

The PAPER SQUADRON scene has a key for each of the first three (X, left and right, up and down).

| Mistake | What you see |
|---|---|
| A row's texture coordinates one block off | Every corner takes its neighbour's place: the shapes fall apart. |
| The filter's weights rounded to whole views | The objects snap from one stored view to the next as they turn. |
| Fewer bits read back | Corners land on a coarser grid; the shapes shake. |
| Dithering left on | Codes are nudged by the dither pattern: the corners jitter, differently in each pixel. |
| `sample` or `half` wrong | Each pixel reads half a texel off: the blend leans toward one stored view, and the objects turn in steps. |
| The roll left out of the slopes | A banking object is drawn level, and its corners slide off the true shape as it rolls. |
| The roll turned the wrong way | The object banks against the turn: a craft dips its left wing while it slides right. Use the roll from `sh4der_bakeview_angles` as it comes. |

## Pitfalls

- **Turn dithering off while the target is drawn.** The read-back must hold the filter's bytes. `vid_set_dithering(true)` puts it back for the rest of the program.
- **The palette format is the whole chip's.** `sh4der_bakeview_palette` sets ARGB8888, so every palette texture in the scene is read that way.
- **Give every row quad 1/w = 1.0 and cover its pixel row whole.** `sh4der_bakeview_send_row` does. A quad with perspective bends its texture coordinates.
- **Keep objects small on screen.** One depth serves the whole object, so a big object near the camera bends. Under about 80 pixels in radius is safe.
- **Turn the slopes before you build the tables.** The tables and the depth table come from the slopes `sh4der_bakeview_screen` gives; the roll goes into the two screen slopes only, never into the depth.
- **Wait for the render before the download.** `sh4der_pvrx_wait_idle` first, then `sh4der_pvrx_vram_download`. The download needs 32-byte aligned RAM.

## Related

- [PVR Extensions](pvrx.md): the wait and the download this routine uses.
- [X-ray silhouettes](xray.md): the first scene of the same disc.
- [PVR fixed-function hacks](../research/pvr-fixed-function-hacks.md): the research page this trick comes from.
- [What do you want to make?](../start-here/what-do-you-want.md).
