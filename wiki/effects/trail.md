---
title: "Motion blur [trail]: how to smear the picture along a fast turn"
tags: [effect, trail, post]
updated: 2026-12-06
sources: [include/sh4der_trail.h, src/sh4der_trail.c, README.md "The trail effect", README.md "Trail tuning", test/trail_test.c]
---
# Motion blur [trail]: how to smear the picture along a fast turn

**What you will learn:** how the trail copies last frame's picture over this one, how far each copy moves with the camera's turn, and how to draw it on the Dreamcast screen.
**For:** a programmer adding a speed boost, a stunned or dizzy view, or a smear on a 640 x 480 screen as the camera turns.

> **In plain words.** When the camera turns fast, a real picture smears, the way a fast-moving thing smears to the eye. This effect lays up to three copies of the picture on top of the new one. Each copy is moved a little further along the turn, so a fast pan streaks. The copies come from the picture already on the screen, so the only picture memory it needs is a 128-byte mask. Use it for a speed boost or a stunned view on a camera that turns fast. It needs the screen at 640 x 480 with no 2X anti-aliasing (edge smoothing).

## Try this first

Streak the picture along a fast camera turn, so a boost reads as fast.

1. After `pvr_init`: `pvr_ptr_t mask = sh4der_trail_setup();`. It turns dithering off, sets the vertical scale to 1.0 and loads the 128-byte mask. NULL means no video memory: draw no trail.
2. At load: `sh4der_trail_reset(&trail);`.
3. Each frame: `sh4der_trail_step(&trail, yaw, pitch, focal_px, focal_px, &f);`.
4. Defaults from the header: `SH4DER_TRAIL_COPIES` 3, `SH4DER_TRAIL_WEIGHT_HI` 0.5, `SH4DER_TRAIL_SPEED_LO` 1.0, `SH4DER_TRAIL_SPEED_HI` 8.0, `SH4DER_TRAIL_SHIFT_MAX` 8, `SH4DER_TRAIL_CUT_RAD` 0.35.
5. In the translucent list, after the world: `sh4der_trail_src_get(&src);` then `sh4der_trail_draw(&src, mask, &f, z);`.

Choosing an effect: [What do you want?](../start-here/what-do-you-want.md). Camera and screen effects: [Camera and screen](../start-here/genre-camera-and-screen.md). Headers: [sh4der_trail.h](../../include/sh4der_trail.h), [sh4der_trail.c](../../src/sh4der_trail.c).

## What it does

The copies are made from the picture already on screen. That picture is the front buffer, read back as a texture. Two things make this work:

- **A column mask.** An 8 x 8 ARGB1555 texture, 128 bytes, puts each column's parity into destination alpha. The front buffer's two 64-bit halves come out swapped on alternate columns. So each copy is drawn in two passes: one for the even columns, where destination alpha is 1, and one for the odd columns, where it is 0.
- **Whole-pixel copies.** A copy moves x by an even number of pixels and y by any number. This keeps the column parity.

A frame has these layers, in this order:

1. **Keep.** Dims the new picture to (1 - weight) and clears destination alpha. It must come first.
2. **Mask.** Writes the column parity into destination alpha.
3. **Copies.** For each copy, an even-column pass and an odd-column pass, each added at the copy's weight.

With `z` as the base, keep is at `z`, the mask at `z + 1`, and copy k at `z + 2 + 2k` and `z + 3 + 2k`. The last layer is at `z + 1 + 2 x copies`. Put the HUD above that.

The weight rises with the camera's speed. It is 0 up to 1 pixel a frame, and full (`SH4DER_TRAIL_WEIGHT_HI`) from 8 pixels a frame. The copies spread from no shift (copy 0) to the full turn (the last copy), each clamped to `SH4DER_TRAIL_SHIFT_MAX`. Each copy gets weight / copies. A turn over `SH4DER_TRAIL_CUT_RAD` in one frame, the first frame, or an angle that is not a number draws no copies.

The weight and the copy offsets come from the camera's turn only. The module has no input for the motion of objects, so a trail behind a fast object is not something it draws.

The maths is inline in the header. `src/sh4der_trail.c` is the KallistiOS drawing, Dreamcast only.

Memory: 128 bytes of video memory for the mask. The history takes no picture memory, because it is the front buffer.

Layer count: keep, mask, and two per copy. Three copies send eight full-screen translucent layers a frame.

No demo draws it yet: `demo/main.c` includes the module with no row. `test/trail_test.c` shows the calls.

## When to use it

- **Yes:** a speed boost, a stunned or dizzy view, a camera that whips round.
- **No:** a camera that is still. The weight is 0 and nothing is drawn.
- **Not for smoothing edges.** The same layers do the [temporal blend](taa.md) with one copy, through `sh4der_trail_draw_taa`. Use that page for smoothing.

## How to add it

At load, after `pvr_init`:

1. `mask = sh4der_trail_setup();`. Keep the result. NULL means no video memory.
2. `sh4der_trail_reset(&trail);`. The next step is then a cut.

Each frame:

3. `sh4der_trail_step(&trail, yaw, pitch, fx, fy, &f);`. Yaw and pitch are in radians (right and up positive). `fx` and `fy` are the focal lengths in pixels.
4. Open the opaque list and draw the world. Close it.
5. Open the translucent list. If `mask` is not NULL and `f.copies > 0`, call `sh4der_trail_src_get(&src);` once, then `sh4der_trail_draw(&src, mask, &f, z);`. The draw sends nothing when the weight is 0, there are no copies, or the mask is NULL.
6. Draw the HUD above the trail's last layer. Close the list and end the scene (`sh4der_pvrx_scene_finish()` with the wait hook on).

### Code sketch

```c
#include <kos.h>
#include "sh4der_trail.h"
#include "sh4der_pvrx.h"

static sh4der_trail_t trail;
static sh4der_trail_src_t src;
static pvr_ptr_t mask;

void trail_load(void) {                       /* after pvr_init, with the screen at 640 x 480 */
    sh4der_pvrx_wait_hook(1);                 /* the woken render wait; (0) again before pvr_shutdown */
    mask = sh4der_trail_setup();              /* NULL: no video memory, draw no trail */
    sh4der_trail_reset(&trail);
}

/* yaw, pitch in radians; focal in pixels; z: the trail's base depth in the translucent list. */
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
| `SH4DER_TRAIL_COPIES` | 3 | History copies along the turn: 2 or 3. Copy k is at k / (copies - 1) of the turn. |
| `SH4DER_TRAIL_WEIGHT_LO` | 0.0 | History share while still (no blur). |
| `SH4DER_TRAIL_WEIGHT_HI` | 0.5 | History share at `SH4DER_TRAIL_SPEED_HI` and faster: the cap. |
| `SH4DER_TRAIL_SPEED_LO` | 1.0 | Pixels a frame below which there is no blur. |
| `SH4DER_TRAIL_SPEED_HI` | 8.0 | Pixels a frame from which the share is full. |
| `SH4DER_TRAIL_SHIFT_MAX` | 8 | Longest copy offset, in pixels: the streak's length cap. |
| `SH4DER_TRAIL_CUT_RAD` | 0.35 | A turn of this many radians in one frame is a cut: no history. |
| `SH4DER_TRAIL_MASK_BYTES` | 128 | The mask's size in video memory. |

## Pitfalls

- **Screen mode.** `sh4der_trail_setup` turns dithering off and sets the vertical scale to 1.0. It does not set the screen mode. The copies read the front buffer as a 640-wide picture, so keep 640 x 480 with no 2X anti-aliasing.
- **One stride user per frame.** The PVR's stride register is shared with the frame textures of [Colour fringe (ca)](ca.md). Never run a trail and a frame texture in one frame.
- **No mask, no copies.** The copy passes need the mask, or the swap shows on every column. `sh4der_trail_draw` and `sh4der_trail_draw_taa` draw nothing when the mask is NULL, so a failed setup shows no trail.
- **Copy offsets are even in x.** `sh4der_trail_step` gives even x offsets. If you build a copy yourself with `sh4der_trail_copy`, keep x even.
- **Layer order.** Keep must come first, because it clears destination alpha. `sh4der_trail_draw` keeps the order.
- **Source once a frame.** Call `sh4der_trail_src_get` once a frame, before the layers.
- **Camera turn only.** The weight and the shifts come from the yaw and pitch you pass. Object motion is not in them.

## Related

- [Smooth edges over time [taa]](taa.md): the history blend, which uses these layers through `sh4der_trail_draw_taa`.
- [Colour fringe (ca)](ca.md): the frame textures, and the stride rule.
- [Camera and screen guide](../start-here/genre-camera-and-screen.md).
- [Horror and night guide](../guides/horror-night-game.md): where a stronger smear of the last frame is wanted.
