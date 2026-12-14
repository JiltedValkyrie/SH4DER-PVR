---
title: "PVR lighting: a model's faces lit without the SH-4"
tags: [effect, bumplit, light, flat-shading, render-target, routine]
updated: 2026-12-07
sources: [include/sh4der_bumplit.h, test/bumplit_test.c, demo/pvrhacks/ph_blocks.h, demo/pvrhacks/ph_s3.c, wiki/reference.md "The bumplit effect", wiki/research/pvr-fixed-function-hacks.md]
---
# PVR lighting: a model's faces lit without the SH-4

![Coloured toy blocks on a grey belt, with light and shade on every face](../images/bumplit.png)

**What you will learn:** how to light a model's faces with the PVR, so the SH-4 works out no face's light (the code is in [`sh4der_bumplit.h`](../../include/sh4der_bumplit.h)); the calls in order; and what goes wrong when a step is off.
**For:** a programmer with flat-faced models (crates, blocks, rocks or other low-polygon props), lit by a fixed sun, with them turning or moving under it, who wants that light off the SH-4.

> **In plain words.** A flat face has one direction, so its light is one number. The PVR has a bump unit that turns a direction stored in a texel, and a light given in the polygon's colour, into a brightness. This trick gives each face of each object one texel holding the face's direction. Each frame, for each object, the program turns the light into the object's own frame and sends one small quad over that object's texels into a hidden picture. That unit lights every texel: each pixel of the hidden picture is now one face's light. The faces on screen are then textured from their own pixel, with their paint as the vertex colour. In the TOY BLOCKS scene of the PVR hacks disc, sixty-four blocks hop along a conveyor this way.

**The point:** the lighting work comes off the SH-4. The SH-4 works out no face's light. Each frame it turns the light into one object's frame and sends one quad and one light word for that object, and the PVR does the rest. The SH-4's time is then free for other work. The cost is a render target pass and a wait before the screen's scene, so whether the frame gets shorter depends on whether the SH-4 or the PVR is the bottleneck. The time freed grows with the number of faces. No timing has been measured. In the TOY BLOCKS scene, the A key switches between the PVR's light and the SH-4's own light, to compare, and the L trigger shows or hides the SH-4 and PVR times, so you can see the difference on the disc.

The unit gives a light level for every texel, a byte's worth, so a model can show many shades. With point sampling, each face is one level. A filtered target blends each face into the next face's light: that is the gradient the TOY BLOCKS scene shows in its filtered mode (the A key).

The saving shows most with many objects, but the number of objects is not a limit: one model with many faces works the same way.

## Try this first

These are the header's defaults (README "Bumplit tuning"):

| Setting | Value |
|---|---|
| `SH4DER_BUMPLIT_STRENGTH` | 0.5: half-Lambert light, where a face turned away from the light is half lit |
| `SH4DER_BUMPLIT_LIFT` | 0: nothing added to the darkest level |
| Direction texture | 32 x 32, twiddled, point sampled, one texel per face |
| Render target | 64 x 64, RGB565, dithering off while it is read back |

1. At load, fill the direction texture with `sh4der_bumplit_texel` for every face of every object, in the object's own frame.
2. Each frame, send one quad an object into the target through `sh4der_bumplit_hdr` and `sh4der_bumplit_quad`, with the word from `sh4der_bumplit_word`.
3. Draw each face that looks toward the eye with the target as its texture, its corners on the middle of its pixel, its paint as the vertex colour.

Header: [sh4der_bumplit.h](../../include/sh4der_bumplit.h). The test program is `test/bumplit_test.c`, run by `make test`. The client is the TOY BLOCKS scene of the PVR hacks disc (`demo/pvrhacks/ph_s3.c`, the scene's model in `ph_blocks.h`). Guide: [Genre guide: light and glow](../start-here/genre-light-and-glow.md).

## What it does

| Step | Who does it | What happens |
|---|---|---|
| 1. Directions (once) | SH-4, at load | Each face's direction, in the object's frame with y up, as one direction texel: the high byte its height above the horizontal (0 lying flat, 255 straight up), the low byte its direction round the vertical (256 to a full turn). |
| 2. The light | SH-4, each frame | The light's direction turned into each object's frame, as a height and a direction (`sh4der_bumplit_angles`), packed into four bytes K1, K2, K3 and Q (`sh4der_bumplit_word`). One word an object. |
| 3. Light the faces | PVR | One quad per object, one pixel per face, into the target. The chip gives each pixel `K1 + K2 sin S + K3 cos S cos(R - Q)` for its texel's height S and direction R, which the word makes equal to `(1 - h) + h N.L`. |
| 4. Draw | PVR | Each face samples its own pixel of the target, times its paint. |

Nothing is read back: the screen's faces read the target directly. The read-back is only for checking.

## When to use it

- Many small flat-shaded objects that turn or move under a fixed sun: blocks on a belt, crates in a hold, rocks rolling down a hill, a field of low-polygon props.
- Objects that turn: the light is turned into each object's frame, so a spinning block's faces stay right.
- Smooth shading has not been tried. With one texel per face and point sampling, each face gets one level. A texel for each vertex normal (true smooth shading) has not been tried, so do not count on it.
- Not for a surface with one direction (a floor, a wall): its light is one number already.

## How to add it

What you need: each object's face directions in its own frame, its turn each frame, a twiddled 16-bit direction texture, a small RGB565 render target, and the pvrx layer for the scene finish ([PVR Extensions](pvrx.md)).

### At load

1. Give each object a run of texels in the direction texture, one per face. Fill them with `sh4der_bumplit_texel(normal)` at their twiddled places (`sh4der_normalmap_twiddle` gives the place of texel x, y).
2. A face that points below the object's horizontal (a bottom) is held at height 0 by `sh4der_bumplit_texel`. Give it a texel of its own after the others: it is lit with its own quad.
3. Load the texture with `pvr_txr_load` and compile the pass's header with `sh4der_bumplit_hdr(&hdr, tex, 32, 32)`.
4. Compile the faces' header: the render target as an RGB565 texture that is not twiddled, point sampled, `PVR_TXRENV_MODULATE`.

### Each frame

5. For each object, turn the light into its frame (the transpose of its turn, times the light's direction) and call `sh4der_bumplit_angles(l, &height, &dir)`.
6. `word = sh4der_bumplit_word(SH4DER_BUMPLIT_STRENGTH, SH4DER_BUMPLIT_LIFT, height, dir)`. For a bottom face, `sh4der_bumplit_flat(1 - h + lift - h * sin(height))`: its N.L is minus the light's height.
7. Begin a scene into the target: `pvr_scene_begin_rtt(target, 64, 64, 64)`. In its opaque list, send the pass's header once, then `sh4der_bumplit_quad(x, y, x + faces, y + 1, 32, 32, word)` for each object over its pixels, and a one-pixel quad with the flat word for its bottom.
8. End the scene through `sh4der_pvrx_scene_finish`, and wait with `sh4der_pvrx_wait_idle` before the screen's scene begins.
9. In the screen's opaque list, for each face that looks toward the eye, set every corner's texture place to the middle of that face's pixel, and its colour to the paint.

### Code sketch

```c
#include "sh4der_bumplit.h"
#include "sh4der_pvrx.h"

static pvr_poly_hdr_t hdr_bump;

void light_pass(pvr_ptr_t target, const float (*l)[3], const unsigned (*at)[2], unsigned objects, unsigned faces) {
    unsigned k;
    uint32_t sq;

    pvr_scene_begin_rtt(target, 64, 64, 64);
    pvr_list_begin(PVR_LIST_OP_POLY);
    sq = ksma_sqsend_begin();                 /* the header goes in through the store queues */
    sq = ksma_sqsend_hdr(sq, &hdr_bump);
    ksma_sqsend_end(sq);
    for (k = 0; k < objects; k++) {
        float e, q;

        sh4der_bumplit_angles(l[k], &e, &q);   /* the light in object k's own frame */
        sh4der_bumplit_quad((float)at[k][0], (float)at[k][1], (float)(at[k][0] + faces), (float)(at[k][1] + 1u), 32, 32,
                            sh4der_bumplit_word(SH4DER_BUMPLIT_STRENGTH, SH4DER_BUMPLIT_LIFT, e, q));
    }
    pvr_list_finish();
    sh4der_pvrx_scene_finish();
    sh4der_pvrx_wait_idle();
}
```

## Settings

| Name | Value | What it does |
|---|---|---|
| `SH4DER_BUMPLIT_STRENGTH` | `0.5f` | h: how much of the level follows N.L. At 0.5 a face turned away from the light is half lit; at 1 it is black |
| `SH4DER_BUMPLIT_LIFT` | `0.0f` | Added to every level, 0 to 1: lifts the darkest faces |

## Variants

| Variant | What changes |
|---|---|
| Full strength (h 1) | Plain Lambert light: faces turned away go black. Hard, high-contrast blocks. |
| A lift | Every level raised: a bright sky that fills the shadows. |
| A filtered target | The faces sample the target with bilinear filtering and their texture places spread over two pixels: each face blends into the next face's light. A soft, wrong look that can pass for rounded edges. |
| Read back for gameplay | `sh4der_pvrx_vram_download` brings the target to RAM: each object's light as numbers, for a game that needs to know which faces are lit. |

## What each mistake looks like

The TOY BLOCKS scene has a key for each of these.

| Mistake | What you see |
|---|---|
| The light not turned into each object's frame (each lit from its own direction) | The blocks' light no longer agrees with the sun or with each other: a lit face sits next to a dark one facing the same way. |
| The light's height rounded to a few steps | The tops jump from one brightness to the next as the blocks rock. |
| The target filtered | Each face runs into the next face's light: the edges smear. |
| A bottom face sent as a direction texel | It is lit as if it pointed sideways: a face that should be dark glows. |

## Pitfalls

- **Keep the direction texture twiddled, and point sample it.** A direction texture that is not twiddled and is filtered hangs the render.
- **Turn dithering off while the target is read back.** Only the read-back needs it; the faces on screen do not.
- **The console's curve is not a true cosine.** `sh4der_bumplit_level` uses a true cosine; allow a few codes when a read-back is compared with it.
- **A direction texel cannot point down.** Light faces below the object's horizontal with their own quad and `sh4der_bumplit_flat`.
- **Do not draw a render target as the pass's direction texture.** The pass reads its own texture, made at load.
- **Wait for the target before the screen's scene.** The faces read it; `sh4der_pvrx_wait_idle` first.

## Related

- [Normal Mapping](normalmap.md): a moving light over a detailed surface, worked out the other way.
- [Baked Views](bakeview.md): the scene before it on the same disc, another render target the PVR fills for the SH-4.
- [PVR Extensions](pvrx.md): the waits and the read-back.
- [PVR fixed-function hacks](../research/pvr-fixed-function-hacks.md): the research page this trick comes from.
- [Genre guide: light and glow](../start-here/genre-light-and-glow.md).
