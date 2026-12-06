---
title: "Smooth edges over time [taa]: how to add the temporal blend"
tags: [effect, taa, post]
updated: 2026-12-06
sources: [include/sh4der_taa.h, include/sh4der_trail.h, src/sh4der_trail.c, include/sh4der_ca.h, README.md "The temporal AA maths", README.md "TAA tuning", README.md "Recommended settings", demo/main.c, demo/matchlight/matchlight.c, test/taa_test.c]
---
# Smooth edges over time [taa]: how to add the temporal blend

**What you will learn:** how the jitter, the weight and the cut work, how to blend last frame into this one on the Dreamcast screen (two ways), and which settings to start from.
**For:** a programmer whose camera mostly rests (a cutscene, a menu over a 3D backdrop, a photo mode) and who wants smoother edges.

> **In plain words.** A straight edge on screen looks like a staircase, because each pixel is either inside the shape or outside it. This effect moves the picture by a fraction of a pixel each frame, and mixes each new picture with the one before. The stairs blur into a smooth line. When the camera turns or walks, the old picture no longer lines up, so the mix is turned down, and a fast enough turn drops the old picture altogether. Use it for scenes where the camera mostly stands still. A moving picture can still leave a faint ghost, a copy of the old picture that trails behind things. The [horror and night guide](../guides/horror-night-game.md) shows where that look helps.

## Try this first

Blend in last frame when the camera is still, and turn the blend down when it moves.

1. At load, `sh4der_taa_init(&taa)`. Each frame, `sh4der_taa_step(&taa, yaw, pitch, fx, fy, &f)`. Yaw and pitch are in radians, and turning right and looking up are positive. `fx` and `fy` are the focal lengths in pixels.
2. Still camera: a history share of 0.675, which is 0.90 times `SH4DER_TAA_WEIGHT_HI` (0.75 by default). Moving camera: 0.30. Never above 0.9.
3. `SH4DER_TAA_CUT_RAD` 0.35: a turn of more than 0.35 radians in one frame is a cut, and that frame keeps no history.
4. Where the history lives. Route 1 uses the picture already on screen (the front buffer): no picture memory, but the screen must be 640 x 480. Route 2 uses two 320 x 240 frame textures: 320 KB, the header's recommended size. Two 640 x 480 textures would be 1,280 KB.

Choosing an effect: [What do you want?](../start-here/what-do-you-want.md). Camera and screen effects: [Camera and screen](../start-here/genre-camera-and-screen.md).

Headers: [sh4der_taa.h](../../include/sh4der_taa.h) (the maths), [sh4der_trail.h](../../include/sh4der_trail.h) and [sh4der_trail.c](../../src/sh4der_trail.c) (route 1's layers), [sh4der_ca.h](../../include/sh4der_ca.h) (route 2's frame textures).

## What it does

The header is maths only. It draws nothing. Each frame it works out five things:

- **Jitter.** One of eight sub-pixel offsets (Halton 2 and 3), centred so that one cycle adds to zero. `f.jitter` is in pixels.
- **Shift.** How far the picture at the screen centre moves when the camera turns (a pure rotation). `f.shift` is that in pixels. `f.copy_px` is the whole-pixel copy offset: x even, y whole.
- **Weight.** The history share. It is full (`SH4DER_TAA_WEIGHT_HI`) while the shift is at most 1 pixel a frame, and falls to `SH4DER_TAA_WEIGHT_LO` at 6 pixels a frame.
- **Cut.** `f.cut` is 1 on the first frame after a reset, on a turn over `SH4DER_TAA_CUT_RAD`, and when an angle is not a number. The weight is then 0.
- **Blend colours.** `sh4der_taa_keep_argb(w)` dims the new picture to (1 - w). `sh4der_taa_add_argb(w)` is the history's colour at weight w.

The caller draws the blend layers. Route 1 uses `sh4der_trail_draw_taa` (Dreamcast only). Route 2 uses `sh4der_ca_quad`. `sh4der_taa_warp` gives where a pixel's history is under the exact rotation, for a client that draws the history with its corners moved.

## When to use it

- **Yes:** cutscenes, menus with a 3D backdrop, photo modes, strategy and puzzle views. Anywhere the camera rests most of the time.
- **Not for** a camera that is always turning. The old picture never lines up with the new one, so moving things ghost. The weight already falls with turns, but a camera that never rests gains little. Use [Motion blur [trail]](trail.md) to show speed, or leave the effect out.
- **Not in the same frame as** another front-buffer or frame-texture route. They share the PVR's one stride register (see Pitfalls).

## How to add it

There are two routes. Both draw the same blend.

- **Route 1, the front buffer.** The picture on screen last frame is the history. The only picture memory is the 128-byte mask of the trail layers. It needs the screen at 640 x 480 with no 2X anti-aliasing.
- **Route 2, two frame textures.** The history is last frame's blended picture, kept in a frame texture. It works at 320 x 240 (the header's recommended size) or at 640 x 480. The TAA row of `demo/main.c` and `lens_resolve` in `demo/matchlight/matchlight.c` use this route.

### Each frame (both routes)

1. Call `sh4der_taa_step(&taa, yaw, pitch, fx, fy, &f)` once. It fills `f` and remembers the angles.
2. Set the weight. The header and the README's "Recommended settings" give the mix. Let `t` be `f.weight / SH4DER_TAA_WEIGHT_HI` (1 standing still, 0 turning fast). Let `w` be the walk speed over 1.5 world units a second (the header's demo value, in your own units), capped at 1. Then the weight is 0 if `f.cut`. Otherwise it is 0.30 + (0.675 - 0.30) times the smaller of `t` and `1 - w`. Write it back into `f.weight`. Never above 0.9. Do not smooth it over time.
3. Jitter the projection. Add `f.jitter[0]` and `f.jitter[1]` to the projection's centre, in pixels (x right, y down). For a projection matrix, `sh4der_taa_jitter_clip(f.jitter, w, h, clip)` gives the same offset in clip units.
4. Draw the world with the jittered projection. Route 2 draws it into a texture instead (below).

### Route 1: the front buffer

At load, after `pvr_init`:

- `sh4der_taa_init(&taa)` fills the jitter table.
- `mask = sh4der_trail_setup()` loads the 128-byte column mask, turns dithering off and sets the vertical scale to 1.0. NULL means there is no video memory: draw no history.

Each frame, after steps 1 to 4:

- In the translucent list, after the world: `sh4der_trail_src_get(&src)` once, then `sh4der_trail_draw_taa(&src, mask, &f, z)`. It draws nothing when the weight is 0, the frame is cut, or the mask is NULL.
- Draw the HUD after it, and end the scene.

### Route 2: two frame textures

At load: `sh4der_ca_setup(&gpu, 1, 2)` holds two 320 x 240 textures (`half` 0 gives full size). It returns 0 when video memory is short. `gpu.short_kb` says how many KB were missing. Then draw no history. Keep an index `cur` (0 or 1).

Each frame, after steps 1 to 3:

1. `sh4der_ca_begin(&gpu, cur)` starts the scene that draws into texture `cur`, in place of `pvr_scene_begin`. Multiply the world's screen positions by `gpu.size.scale`.
2. Draw the world in the opaque list, with the jittered projection (step 3 above).
3. In the translucent list, after the world, if `f.weight > 0` and not `f.cut`: `sh4der_ca_quad(&gpu, cur ^ 1u, f.weight, (float)f.copy_px[0], (float)f.copy_px[1], z, gpu.size.scale)`. This draws last frame's texture over the new picture at alpha `f.weight`, moved by the copy offset. Texture `cur` now holds this frame's blend, which is next frame's history.
4. End the texture's scene: `pvr_list_finish()`, then `sh4der_pvrx_scene_finish()` with the wait hook on. Then `sh4der_pvrx_wait_idle()`. The screen must not read the texture until its render is done.
5. Begin the screen's scene. Draw texture `cur` with `sh4der_ca_quad(&gpu, cur, 1.0f, 0.0f, 0.0f, z, 1.0f)` in the opaque list. Draw the HUD. End the scene.
6. `cur ^= 1u`.

### Code sketch (route 1)

```c
#include <kos.h>
#include "sh4der_taa.h"
#include "sh4der_trail.h"

#define FOCAL_PX  320.0f   /* the projection's focal length in pixels, from your camera */
#define WALK_FULL 1.5f     /* walk speed (world units a second) that counts as moving */

static sh4der_taa_t taa;
static sh4der_taa_frame_t tf;
static sh4der_trail_src_t src;
static pvr_ptr_t mask;

void taa_load(void) {                      /* after pvr_init, with the screen at 640 x 480 */
    sh4der_taa_init(&taa);
    mask = sh4der_trail_setup();           /* NULL: no video memory, so no history at all */
}

/* yaw, pitch in radians; walk in world units a second; z: the layers' depth. */
void taa_frame(float yaw, float pitch, float walk, float z) {
    const float still = 0.675f, moving = 0.30f;
    float t, w, k;

    sh4der_taa_step(&taa, yaw, pitch, FOCAL_PX, FOCAL_PX, &tf);
    t = tf.weight / SH4DER_TAA_WEIGHT_HI;           /* 1 still .. 0 turning fast */
    w = walk / WALK_FULL;
    if (w > 1.0f) w = 1.0f;
    k = t < 1.0f - w ? t : 1.0f - w;                /* the slower of the two measures */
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
| `SH4DER_TAA_WEIGHT_HI` | 0.75 | History share while the camera is still. The recommended still share is 0.675, which is 0.90 of this. |
| `SH4DER_TAA_WEIGHT_LO` | 0.0 | History share at `SH4DER_TAA_SPEED_HI` and faster. |
| `SH4DER_TAA_SPEED_LO` | 1.0 | Pixels a frame up to which the share is full. |
| `SH4DER_TAA_SPEED_HI` | 6.0 | Pixels a frame from which the share is `WEIGHT_LO`. |
| `SH4DER_TAA_CUT_RAD` | 0.35 | A turn of this many radians in one frame is a cut: no history that frame. |
| `SH4DER_TAA_PHASES` | 8 | Jitter phases in one cycle (Halton 2 and 3). |
| `SH4DER_TAA_JITTER_AMP` | 1.0 | Scale on the jitter. |

Values that are not macros, from the README's "Recommended settings": still share 0.675, moving share 0.30, and a cap of 0.9. The walk speed of 1.5 world units a second is from the header's recommended block (`include/sh4der_taa.h`).

Memory: route 1 takes the 128-byte mask. Route 2 takes two frame textures: 320 KB at 320 x 240 (160 KB each), or 1,280 KB at 640 x 480 (640 KB each).

## Pitfalls

- **Yaw sign.** The step takes the angles as they are. If your yaw turns the other way, pass the negated angle.
- **Weight above 0.9.** A ghost lasts about 1 / (1 - weight) frames: three frames at 0.675, and ten or more past 0.9.
- **Blending only the frame before.** That is sharper in motion and flickers more at rest. Keep the blend as the history. Route 1 does this on its own, because the front buffer holds the blended picture. Route 2 must draw the blend into its texture (step 3).
- **Use the mixed weight.** Both draws read `f.weight` and `f.cut`. Write the mixed weight back before the draw.
- **Route 1 without a mask.** `sh4der_trail_draw_taa` draws nothing when the mask is NULL (a failed `sh4der_trail_setup`), so the frame shows no blend.
- **One route in a frame.** The PVR has one stride register. The front-buffer copy and every frame texture share it, so never run both in one frame.
- **Route 1 screen mode.** `sh4der_trail_setup` turns dithering off and sets the vertical scale. It does not set the screen mode. Keep 640 x 480 with no 2X anti-aliasing.
- **After a camera jump,** call `sh4der_taa_reset(&taa)`. The next step is then a cut.
- **Angles that are not a number** count as a cut, and are not kept.

## Related

- [Motion blur [trail]](trail.md): the layers route 1 draws, and the speed blur that uses them.
- [Colour fringe (ca)](ca.md): the frame textures that route 2 uses.
- [Camera and screen guide](../start-here/genre-camera-and-screen.md).
- [Horror and night guide](../guides/horror-night-game.md#ghosting-with-taa): where a faint ghost of the last frame is wanted.
