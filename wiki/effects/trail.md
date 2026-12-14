---
title: "Motion Blur"
tags: [effect, trail, post]
updated: 2026-12-06
sources: [include/sh4der_trail.h, src/sh4der_trail.c, wiki/reference.md "The trail effect", wiki/reference.md "Trail tuning", test/trail_test.c]
---
# Motion Blur

**What you will learn:** how the trail lays last frame's picture over this one, how far each copy moves as the camera turns, and how to draw it on the Dreamcast's screen.
**For:** a programmer adding a speed boost, a stunned or dizzy view, or a smear on a 640 x 480 screen as the camera turns.

> **In plain words.** When a camera turns fast, a real picture smears, just as a fast-moving object smears to the eye. This effect lays up to three copies of the picture over the new one. Each copy is moved a little further along the turn, so a fast pan streaks. The copies come from the picture already on the screen, so the only extra memory it needs is a 128-byte mask in video memory. Use it for a speed boost or a stunned view on a camera that turns fast. It needs the screen at 640 x 480 with no 2X anti-aliasing (edge smoothing).

## Try this first

Streak the picture along a fast camera turn, so a boost reads as fast.

1. After `pvr_init`, call `pvr_ptr_t mask = sh4der_trail_setup();`. It turns dithering off, sets the vertical scale to 1.0 and loads the 128-byte mask. NULL means there is no video memory for the mask: draw no trail.
2. At load, call `sh4der_trail_reset(&trail);`.
3. Each frame, call `sh4der_trail_step(&trail, yaw, pitch, focal_px, focal_px, &f);`. This works out the frame's layers from the camera's turn.
4. The header's defaults: `SH4DER_TRAIL_COPIES` 3, `SH4DER_TRAIL_WEIGHT_HI` 0.5, `SH4DER_TRAIL_SPEED_LO` 1.0, `SH4DER_TRAIL_SPEED_HI` 8.0, `SH4DER_TRAIL_SHIFT_MAX` 8, `SH4DER_TRAIL_CUT_RAD` 0.35.
5. In the translucent list, after the world, call `sh4der_trail_src_get(&src);` and then `sh4der_trail_draw(&src, mask, &f, z);`.

Choosing an effect: [What do you want?](../start-here/what-do-you-want.md). Camera and screen effects: [Camera and screen](../start-here/genre-camera-and-screen.md). Headers: [sh4der_trail.h](../../include/sh4der_trail.h), [sh4der_trail.c](../../src/sh4der_trail.c).

## What it does

The copies are made from the picture already on the screen. That picture is the front buffer (the memory the screen is showing), and it is read back as a texture. Two things make this work:

- **A column mask.** This is an 8 x 8 ARGB1555 texture, 128 bytes, that puts each column's parity (whether the column is even or odd) into destination alpha (a spare value kept with each pixel). The front buffer's two 64-bit halves come out swapped on alternate columns. So each copy is drawn in two passes: one for the even columns, where destination alpha is 1, and one for the odd columns, where it is 0.
- **Whole-pixel copies.** A copy moves the picture an even number of pixels sideways (x), and any number of pixels up or down (y). This keeps each column's parity.

A frame is drawn as these layers, in this order:

1. **Keep.** Scales the new picture to (1 - weight) of its brightness, and clears destination alpha. It must come first.
2. **Mask.** Writes the column parity into destination alpha.
3. **Copies.** For each copy, one pass for the even columns and one for the odd columns, each added at the copy's weight.

With `z` as the base depth, keep is at `z`, the mask at `z + 1`, and copy k (counting from 0) at `z + 2 + 2k` and `z + 3 + 2k`. The last layer is at `z + 1 + 2 x copies`. Put the HUD (the on-screen display) above that.

The weight rises with the camera's speed. It is 0 at speeds up to 1 pixel a frame, and it is full (`SH4DER_TRAIL_WEIGHT_HI`) from 8 pixels a frame. The copies spread from no shift (copy 0) to the full turn (the last copy), and each shift is capped at `SH4DER_TRAIL_SHIFT_MAX` pixels. Each copy gets the weight divided by the number of copies. A turn of more than `SH4DER_TRAIL_CUT_RAD` radians in one frame draws no copies. Nor does the first frame, or an angle that is not a number.

The weight and the copy offsets come from the camera's turn only. The module has no input for the motion of objects, so it does not draw a trail behind a fast object.

The maths is in the header. `src/sh4der_trail.c` holds the drawing code, which uses KallistiOS (the Dreamcast's system library). It works on the Dreamcast only.

Memory: the mask takes 128 bytes of video memory. The history takes no extra picture memory, because it is the front buffer itself.

How many layers: keep, the mask, and two for each copy. Three copies send eight full-screen translucent layers in a frame.

To see the calls in order, read `test/trail_test.c`.

## When to use it

- **Yes:** a speed boost, a stunned or dizzy view, a camera that whips round.
- **No:** a camera that is still. The weight is 0 and nothing is drawn.
- **Not for smoothing edges.** The same layers can do the [temporal blend](taa.md) (the blend across frames that smooths edges) with one copy, through `sh4der_trail_draw_taa`. For smoothing, use that page.

## How to add it

At load, after `pvr_init`:

1. Call `mask = sh4der_trail_setup();` and keep the result. NULL means there is no video memory.
2. Call `sh4der_trail_reset(&trail);`. The next step is then treated as a cut: no history, so no copies.

Each frame:

3. Call `sh4der_trail_step(&trail, yaw, pitch, fx, fy, &f);`. Yaw and pitch are the camera's turn in radians (right and up are positive). `fx` and `fy` are the focal lengths, in pixels.
4. Open the opaque list (the solid polygons) and draw the world. Close it.
5. Open the translucent list (the see-through polygons). If `mask` is not NULL and `f.copies > 0`, call `sh4der_trail_src_get(&src);` once, then `sh4der_trail_draw(&src, mask, &f, z);`. The draw sends nothing when the weight is 0, when there are no copies, or when the mask is NULL.
6. Draw the HUD above the trail's last layer. Close the list, and end the scene with `sh4der_pvrx_scene_finish()`. Use that call and not `pvr_scene_finish()` while the wait hook is on. The wait hook is a switch, turned on at load, that makes the program's wait for the PVR (the Dreamcast's graphics chip, see the [glossary](../glossary.md)) wake as soon as the drawing is done. Only the scenes ended through this call are counted for that wait ([PVR Extensions](pvrx.md)).

### Code sketch

```c
#include <kos.h>
#include "sh4der_trail.h"
#include "sh4der_pvrx.h"

static sh4der_trail_t trail;
static sh4der_trail_src_t src;
static pvr_ptr_t mask;

void trail_load(void) {                       /* after pvr_init, with the screen at 640 x 480 */
    sh4der_pvrx_wait_hook(1);                 /* turns on the render wait that wakes as soon as the render is done; call with 0 again before pvr_shutdown */
    mask = sh4der_trail_setup();              /* NULL: no video memory, draw no trail */
    sh4der_trail_reset(&trail);
}

/* yaw and pitch in radians; focal in pixels; z: the trail's base depth in the translucent list. */
void trail_frame(float yaw, float pitch, float focal, float z) {
    sh4der_trail_frame_t f;

    sh4der_trail_step(&trail, yaw, pitch, focal, focal, &f);
    pvr_scene_begin();
    pvr_list_begin(PVR_LIST_OP_POLY);
    /* the world */
    pvr_list_finish();
    pvr_list_begin(PVR_LIST_TR_POLY);
    if (mask && f.copies > 0) {
        sh4der_trail_src_get(&src);           /* the front buffer: last frame's picture */
        sh4der_trail_draw(&src, mask, &f, z);
    }
    /* the HUD above z + 1 + 2 * copies goes here */
    pvr_list_finish();
    sh4der_pvrx_scene_finish();               /* every scene, while the wait hook is on */
}
```

## Settings that matter

| Macro | Default | What it does |
|---|---|---|
| `SH4DER_TRAIL_COPIES` | 3 | How many copies of the earlier picture are laid along the turn: 2 or 3. Copy k is at k / (copies - 1) of the turn. |
| `SH4DER_TRAIL_WEIGHT_LO` | 0.0 | The weight of the earlier picture while the camera is still (no blur). |
| `SH4DER_TRAIL_WEIGHT_HI` | 0.5 | The weight of the earlier picture at `SH4DER_TRAIL_SPEED_HI` and faster. This is the cap. |
| `SH4DER_TRAIL_SPEED_LO` | 1.0 | The speed, in pixels a frame, below which there is no blur. |
| `SH4DER_TRAIL_SPEED_HI` | 8.0 | The speed, in pixels a frame, from which the weight is full. |
| `SH4DER_TRAIL_SHIFT_MAX` | 8 | The longest copy offset, in pixels. It caps the length of the streak. |
| `SH4DER_TRAIL_CUT_RAD` | 0.35 | A turn of this many radians in one frame counts as a cut, with no history. |
| `SH4DER_TRAIL_MASK_BYTES` | 128 | The mask's size in video memory, in bytes. |

## Pitfalls

- **Load the texture before the transfer queue starts.** The texture goes into video memory by PVR DMA, and the transfer queue (`sh4der_dmaq`) holds that channel from `sh4der_dmaq_init` on, so the copy is refused. Call the setup before `sh4der_dmaq_init`, between scenes.
- **Screen mode.** `sh4der_trail_setup` turns dithering off and sets the vertical scale to 1.0. It does not set the screen mode. The copies read the front buffer as a 640-wide picture, so keep 640 x 480 with no 2X anti-aliasing.
- **One stride user per frame.** The PVR's stride register (the setting for the width of one row of the picture in memory) is shared with the frame textures of [Chromatic Aberration](ca.md). A frame texture is the picture drawn into a texture instead of onto the screen, and then drawn onto the screen. Never use a trail and a frame texture in the same frame.
- **No mask, no copies.** The copy passes need the mask. Without it, the swap shows on every column. `sh4der_trail_draw` and `sh4der_trail_draw_taa` draw nothing when the mask is NULL, so a failed setup shows no trail.
- **Copy offsets are even in x.** `sh4der_trail_step` gives even x offsets (sideways). If you build a copy yourself with `sh4der_trail_copy`, keep x even.
- **Layer order.** Keep must come first, because it clears destination alpha. `sh4der_trail_draw` keeps that order.
- **Source once a frame.** Call `sh4der_trail_src_get` once a frame, before the layers.
- **Camera turn only.** The weight and the shifts come from the yaw and pitch you pass. Object motion is not part of them.

## Related

- [Temporal Anti-Aliasing](taa.md): the blend with earlier pictures, which uses these layers through `sh4der_trail_draw_taa`.
- [Chromatic Aberration](ca.md): the frame textures, and the stride rule.
- [Camera and screen guide](../start-here/genre-camera-and-screen.md).
- [Horror and night guide](../guides/horror-night-game.md): where a stronger smear of the last frame is wanted.
