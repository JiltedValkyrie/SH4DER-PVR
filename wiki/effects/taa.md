---
title: "Smooth edges over time [taa]: how to add the temporal blend"
tags: [effect, taa, post]
updated: 2026-12-06
sources: [include/sh4der_taa.h, include/sh4der_trail.h, src/sh4der_trail.c, include/sh4der_ca.h, README.md "The temporal AA maths", README.md "TAA tuning", README.md "Recommended settings", demo/main.c, demo/matchlight/matchlight.c, test/taa_test.c]
---
# Smooth edges over time [taa]: how to add the temporal blend

![Edges of a pillar with temporal anti-aliasing off and on](../images/taa.png)

**What you will learn:** how the small nudge each frame (the jitter), the blend amount (the weight) and the reset on a fast turn (the cut) work; how to blend last frame into this one on the Dreamcast, in two ways; and which settings to start from.
**For:** a programmer whose camera mostly rests (a cutscene, a menu over a 3D backdrop, a photo mode) and who wants smoother edges.

> **In plain words.** A straight edge on screen looks like a staircase, because each pixel is either inside the shape or outside it. This effect moves the picture by a fraction of a pixel each frame, and mixes each new picture with the one before. The stairs blur into a smooth line. When the camera turns or walks, the old picture no longer lines up, so its share of the mix is turned down. A fast enough turn drops the old picture altogether. Use it for scenes where the camera mostly stands still. A moving picture can still leave a faint ghost, a copy of the old picture that trails behind things. The [horror and night guide](../guides/horror-night-game.md) shows where that look helps.

## Try this first

Blend last frame into this one while the camera is still, and turn the blend down as the camera moves.

1. At load, call `sh4der_taa_init(&taa)`. Each frame, call `sh4der_taa_step(&taa, yaw, pitch, fx, fy, &f)`. Yaw and pitch are angles in radians. Turning right and looking up count as positive. `fx` and `fy` are the focal lengths, in pixels.
2. The history share is the part of the mix that comes from the old picture. For a still camera, use 0.675, which is 0.90 times `SH4DER_TAA_WEIGHT_HI` (0.75 by default). For a moving camera, use 0.30. Never go above 0.9.
3. A turn of more than `SH4DER_TAA_CUT_RAD` (0.35) radians in one frame counts as a cut. That frame keeps no history.
4. Choose where the history is kept. Route 1 uses the picture already on the screen (the front buffer). It needs no picture memory, but the screen must be 640 x 480. Route 2 uses two 320 x 240 frame textures (pictures kept in video memory). They take 320 KB, which is the size the header recommends. Two 640 x 480 textures would take 1,280 KB.

If you are not sure which effect you need, see [What do you want?](../start-here/what-do-you-want.md). For camera and screen effects, see [Camera and screen](../start-here/genre-camera-and-screen.md).

Headers and source: [sh4der_taa.h](../../include/sh4der_taa.h) (the maths), [sh4der_trail.h](../../include/sh4der_trail.h) and [sh4der_trail.c](../../src/sh4der_trail.c) (the layers that route 1 draws), [sh4der_ca.h](../../include/sh4der_ca.h) (route 2's frame textures).

## What it does

The header is maths only. It draws nothing. Each frame it works out five things:

- **Jitter.** One of eight sub-pixel offsets (fractions of a pixel), taken from the Halton 2 and 3 sequences (evenly spread sets of numbers). Each offset is centred so that one full cycle adds up to zero. `f.jitter` is in pixels.
- **Shift.** How far the picture at the centre of the screen moves when the camera turns. The turn is treated as a pure rotation. `f.shift` holds that in pixels. `f.copy_px` is the offset for copying the old picture, in whole pixels: x is even, and y is a whole number.
- **Weight.** The history share, meaning how much of the old picture goes into the mix. It is full (`SH4DER_TAA_WEIGHT_HI`) while the shift is at most 1 pixel per frame. It falls to `SH4DER_TAA_WEIGHT_LO` at 6 pixels per frame.
- **Cut.** `f.cut` is 1 on the first frame after a reset, on a turn bigger than `SH4DER_TAA_CUT_RAD`, and when an angle is not a number (NaN). The weight is then 0.
- **Blend colours.** `sh4der_taa_keep_argb(w)` gives the colour that dims the new picture to (1 - w). `sh4der_taa_add_argb(w)` gives the colour for the old picture at weight w.

Your program draws the blend layers. Route 1 uses `sh4der_trail_draw_taa` (Dreamcast only). Route 2 uses `sh4der_ca_quad`. `sh4der_taa_warp` gives the place where a pixel's history is found under the exact rotation. Use it for a program that draws the history with its corners moved.

## When to use it

- **Yes:** cutscenes, menus with a 3D backdrop, photo modes, strategy and puzzle views. Anywhere the camera rests most of the time.
- **Not for** a camera that is always turning. The old picture never lines up with the new one, so moving things leave ghosts. The weight already falls as the camera turns, but a camera that never rests gains little from this. For showing speed, use [Motion blur [trail]](trail.md), or leave the effect out.
- **Not in the same frame as** another route that uses the front buffer or a frame texture. They share one stride register (the setting that gives the distance from one line of picture memory to the next) in the PVR, the Dreamcast's graphics chip (see the [glossary](../glossary.md)). See Pitfalls.

## How to add it

There are two routes. Both draw the same blend.

- **Route 1, the front buffer.** The picture on the screen from last frame is the history. The only picture memory it uses is a 128-byte mask for the trail layers. It needs the screen at 640 x 480 with no 2X anti-aliasing.
- **Route 2, two frame textures.** The history is last frame's blended picture, kept in a frame texture. It works at 320 x 240 (the size the header recommends) or at 640 x 480. The TAA setting in `demo/main.c` (each effect in the demo is one line of its on-screen list, which the pad switches on and off and tunes live) and `lens_resolve` in `demo/matchlight/matchlight.c` use this route.

### Each frame (both routes)

1. Call `sh4der_taa_step(&taa, yaw, pitch, fx, fy, &f)` once. It fills `f` and remembers the angles.
2. Set the weight. The header and the README's "Recommended settings" section give the mix. Call `t` the value `f.weight / SH4DER_TAA_WEIGHT_HI`: it is 1 when the camera stands still, and 0 when it turns fast. Call `w` the walk speed divided by 1.5 world units per second (the header's demo value, in your own units), capped at 1. Then the weight is 0 if `f.cut` is set. Otherwise it is 0.30 + (0.675 - 0.30) times the smaller of `t` and `1 - w`. Write the result back into `f.weight`. Never let it go above 0.9. Do not smooth it over time.
3. Jitter the projection. Add `f.jitter[0]` and `f.jitter[1]` to the projection's centre, in pixels (x goes right, y goes down). If you work with a projection matrix, `sh4der_taa_jitter_clip(f.jitter, w, h, clip)` gives the same offset in clip units, the units the matrix works in. Here `w` and `h` are the screen's width and height in pixels, not the walk speed from step 2.
4. Draw the world with the jittered projection. Route 2 draws it into a texture instead (see below).

### Route 1: the front buffer

At load, after `pvr_init`:

- `sh4der_taa_init(&taa)` fills the jitter table.
- `mask = sh4der_trail_setup()` loads the 128-byte column mask, turns dithering off, and sets the vertical scale to 1.0. NULL means there is no video memory, so draw no history.

Each frame, after steps 1 to 4:

- In the translucent list, after the world: call `sh4der_trail_src_get(&src)` once, then `sh4der_trail_draw_taa(&src, mask, &f, z)`. It draws nothing when the weight is 0, when the frame is cut, or when the mask is NULL.
- Draw the HUD (the on-screen display) after it, and end the scene.

### Route 2: two frame textures

At load, call `sh4der_ca_setup(&gpu, 1, 2)`, which sets up two 320 x 240 textures (`half` 0 gives full size). It returns 0 when video memory is short, and `gpu.short_kb` says how many KB were missing. If it returns 0, draw no history. Keep an index `cur`, which is 0 or 1.

Each frame, after steps 1 to 3:

1. Call `sh4der_ca_begin(&gpu, cur)`. It starts the scene that draws into texture `cur`, and you use it in place of `pvr_scene_begin`. Multiply the world's screen positions by `gpu.size.scale`.
2. Draw the world in the opaque list, with the jittered projection (step 3 above).
3. In the translucent list, after the world, and only if `f.weight` is above 0 and `f.cut` is not set, call `sh4der_ca_quad(&gpu, cur ^ 1u, f.weight, (float)f.copy_px[0], (float)f.copy_px[1], z, gpu.size.scale)`. This draws last frame's texture (the other one, `cur ^ 1u`) over the new picture at alpha `f.weight`, moved by the copy offset. Texture `cur` now holds this frame's blend, which becomes next frame's history.
4. End the texture's scene. Call `pvr_list_finish()`, then `sh4der_pvrx_scene_finish()` with the wait hook turned on (the hook makes the program's waits for the PVR end the moment a picture is finished; see [PVR extras [pvrx]](pvrx.md)). Then call `sh4der_pvrx_wait_idle()`. The screen must not read the texture until its render is done.
5. Begin the screen's scene. Draw texture `cur` in the opaque list with `sh4der_ca_quad(&gpu, cur, 1.0f, 0.0f, 0.0f, z, 1.0f)`. Draw the HUD. End the scene.
6. Switch the index with `cur ^= 1u`, so the next frame uses the other texture.

### Code sketch (route 1)

```c
#include <kos.h>
#include "sh4der_taa.h"
#include "sh4der_trail.h"

#define FOCAL_PX  320.0f   /* the projection's focal length in pixels, from your camera */
#define WALK_FULL 1.5f     /* the walk speed, in world units per second, that counts as full movement */

static sh4der_taa_t taa;
static sh4der_taa_frame_t tf;
static sh4der_trail_src_t src;
static pvr_ptr_t mask;

void taa_load(void) {                      /* after pvr_init, with the screen at 640 x 480 */
    sh4der_taa_init(&taa);
    mask = sh4der_trail_setup();           /* NULL: no video memory, so no history at all */
}

/* yaw, pitch in radians; walk in world units per second; z: the layers' depth. */
void taa_frame(float yaw, float pitch, float walk, float z) {
    const float still = 0.675f, moving = 0.30f;
    float t, w, k;

    sh4der_taa_step(&taa, yaw, pitch, FOCAL_PX, FOCAL_PX, &tf);
    t = tf.weight / SH4DER_TAA_WEIGHT_HI;           /* 1 still .. 0 turning fast */
    w = walk / WALK_FULL;
    if (w > 1.0f) w = 1.0f;
    k = t < 1.0f - w ? t : 1.0f - w;                /* the smaller of the two */
    tf.weight = tf.cut ? 0.0f : moving + (still - moving) * k;

    pvr_scene_begin();
    pvr_list_begin(PVR_LIST_OP_POLY);
    /* the world, with the projection centre moved by tf.jitter[0] and tf.jitter[1] */
    pvr_list_finish();
    pvr_list_begin(PVR_LIST_TR_POLY);
    if (mask) {                                     /* never call the draw with no mask */
        sh4der_trail_src_get(&src);
        sh4der_trail_draw_taa(&src, mask, &tf, z);
    }
    /* the HUD goes here, after the blend */
    pvr_list_finish();
    pvr_scene_finish();                             /* route 1 keeps the wait hook off, so the plain finish is right */
}
```

## Settings that matter

| Macro | Default | What it does |
|---|---|---|
| `SH4DER_TAA_WEIGHT_HI` | 0.75 | The history share while the camera stands still. The recommended still share, 0.675, is 0.90 of this. |
| `SH4DER_TAA_WEIGHT_LO` | 0.0 | The history share at `SH4DER_TAA_SPEED_HI` pixels per frame, and faster. |
| `SH4DER_TAA_SPEED_LO` | 1.0 | The speed, in pixels per frame, up to which the history share stays full. |
| `SH4DER_TAA_SPEED_HI` | 6.0 | The speed, in pixels per frame, from which the history share is `WEIGHT_LO`. |
| `SH4DER_TAA_CUT_RAD` | 0.35 | A turn of more than this many radians in one frame counts as a cut, so that frame keeps no history. |
| `SH4DER_TAA_PHASES` | 8 | The number of jitter steps in one cycle (Halton 2 and 3). |
| `SH4DER_TAA_JITTER_AMP` | 1.0 | How big the jitter is, as a scale. |

These values are not macros. They come from the README's "Recommended settings" section: a still share of 0.675, a moving share of 0.30, and a cap of 0.9. The walk speed of 1.5 world units per second comes from the header's recommended block (`include/sh4der_taa.h`).

Memory: route 1 takes the 128-byte mask. Route 2 takes two frame textures: 320 KB at 320 x 240 (160 KB each), or 1,280 KB at 640 x 480 (640 KB each).

## Pitfalls

- **Yaw sign.** The step takes the angles as they are. If your yaw turns the other way round, pass the negated angle.
- **Weight above 0.9.** A ghost lasts about 1 / (1 - weight) frames. That is about three frames at 0.675, and ten or more frames past 0.9.
- **Blending only the frame before.** If each frame is blended with the one frame before it alone, the picture looks sharper in motion but flickers more at rest. Keep the blended result as the history, so that each frame carries a share of the frames before it. Route 1 does this on its own, because the front buffer already holds the blended picture. Route 2 must draw the blend into its texture (step 3).
- **Use the mixed weight.** The mixed weight is the history share that step 2 works out, which is 0 on a cut. Both draws read `f.weight` and `f.cut`. Write the mixed weight back into `f.weight` before the draw.
- **Route 1 without a mask.** `sh4der_trail_draw_taa` draws nothing when the mask is NULL (which happens when `sh4der_trail_setup` failed), so the frame shows no blend.
- **One route in a frame.** The PVR has one stride register, and the front-buffer copy and every frame texture share it. So never run both routes in one frame.
- **Route 1 screen mode.** `sh4der_trail_setup` turns dithering off and sets the vertical scale. It does not set the screen mode. Keep 640 x 480 with no 2X anti-aliasing.
- **After a camera jump,** call `sh4der_taa_reset(&taa)`. The next step then counts as a cut.
- **Angles that are not numbers** count as a cut, and nothing from them is kept.

## Related

- [Motion blur [trail]](trail.md): the layers that route 1 draws, and the speed blur that uses them.
- [Colour fringe (ca)](ca.md): the frame textures that route 2 uses.
- [Camera and screen guide](../start-here/genre-camera-and-screen.md).
- [Horror and night guide](../guides/horror-night-game.md#ghosting-with-temporal-smoothing): where a faint ghost of the last frame is wanted on purpose.
