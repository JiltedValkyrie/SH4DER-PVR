---
title: "Metaballs: Blobs Joined by an Alpha Threshold"
tags: [effect, blobs, metaballs, blend, render-target, routine]
updated: 2026-12-07
sources: [include/sh4der_blobs.h, test/blobs_test.c, demo/pvrhacks/ph_lava.h, demo/pvrhacks/ph_s5.c, wiki/reference.md "The blobs effect", wiki/research/pvr-fixed-function-hacks.md]
---
# Metaballs: Blobs Joined by an Alpha Threshold

![A lava pool with dark crust joined into one blob shape, its edge a bright orange rim](../images/blobs.png)

**What you will learn:** how to make the PVR join soft blobs into one liquid shape each frame (metaballs), with no work per pixel on the SH-4; the calls in order; and what goes wrong when a step is off.
**For:** a programmer who wants lava, slime, ink, mercury or puddles whose edges run together where they meet and pull apart again.

> **In plain words.** Give each blob a soft glow: strong in the middle, fading to nothing at the edge. Add the glows of all the blobs together, then keep only the places where the total is over some level. A blob on its own passes the level only near its middle, so it shows as a small round shape. Two blobs side by side add up in the gap between them too, so the gap passes the level and the two shapes join with a smooth neck. The PVR does all of it. Each blob is one quad added into a hidden picture, and the chip's write setting turns the picture's one alpha bit into "is the total over the level here?". In the LAVA POOL scene of the PVR hacks disc, 12 blobs of lava drift, swell and shrink in a pool of rock, joining and parting.

## Try this first

These are the header's defaults (README "Blobs tuning"):

| Setting | Value |
|---|---|
| `SH4DER_BLOBS_TEX` | A 64 x 64 blob texture, 8-bit palette, twiddled, filtered |
| `SH4DER_BLOBS_BANK` | Palette bank 1, ARGB8888, the smooth curve |
| `SH4DER_BLOBS_STRENGTH` | 160: each blob's vertex alpha |
| `SH4DER_BLOBS_THRESHOLD` | 128: where the sum is cut |
| `SH4DER_BLOBS_RIM` | 96: a second picture cut lower, for a rim |
| Render target | 256 x 256, written as ARGB1555 |

1. At load, make the texture with `sh4der_blobs_texels`, load it twiddled, fill the palette with `sh4der_blobs_palette`, and compile the headers.
2. Each frame, add every blob's quad into the target, then set the threshold, finish the scene, wait for the render, and put the threshold back.
3. Draw the target on screen with `sh4der_blobs_hdr_show`: only the pixels whose bit is 1 show.

Header: [sh4der_blobs.h](../../include/sh4der_blobs.h). The test program is `test/blobs_test.c`, run by `make test`. The client is the LAVA POOL scene of the PVR hacks disc (`demo/pvrhacks/ph_s5.c`, the scene's model in `ph_lava.h`). Guide: [Genre guide: water and weather](../start-here/genre-water-and-weather.md).

## What it does

| Step | Who does it | What happens |
|---|---|---|
| 1. The glow (once) | SH-4, at load | A 64 x 64 texture holding 255 (1 - r^2) as palette indices, r the distance from the middle. The palette turns each index into a level, in the alpha and in the colour. |
| 2. Blobs | SH-4, each frame | One quad per blob (`sh4der_blobs_quad`): its place and size, its colour in the vertex colour, its strength in the vertex alpha. |
| 3. Add | PVR | Every quad is added into the target with blend one and one. The alphas and the colours add up, each held at 255. |
| 4. Cut | PVR | The target is written as ARGB1555 with an alpha threshold in the chip's write control register: the one alpha bit is 1 where the sum is at or over the threshold. |
| 5. Show | PVR | The target is drawn on screen, blended by its alpha bit: bit 1 shows the colour sum, bit 0 nothing. |

Nothing is read back: the screen reads the target directly. The read-back is only for checking.

## When to use it

- A liquid that splits and joins: lava, slime, a lava lamp, ink spreading in water, mercury beads, cells under a microscope.
- Puddles that join as they fill, splashes whose crowns run together, drips that merge.
- Not for a shape that must keep its outline when two touch (bubbles that bounce off each other): metaballs always join.

## How to add it

What you need: the blobs' places, sizes and strengths each frame, a render target, one palette bank to yourself, and the pvrx layer for the waits ([PVR Extensions](pvrx.md)).

### At load

1. Make the texture: `sh4der_blobs_texels(idx, 64)` into RAM, then `pvr_txr_load_ex(idx, tex, 64, 64, PVR_TXRLOAD_8BPP)`, which twiddles it as it loads.
2. With the PVR idle, `sh4der_blobs_palette(SH4DER_BLOBS_BANK, SH4DER_BLOBS_SMOOTH)`. This sets the palette format to ARGB8888 for the whole chip.
3. Allocate the target: 256 x 256 at 2 bytes per pixel is 128 KB.
4. Compile the add header with `sh4der_blobs_hdr_add(&hdr_add, tex, 64, SH4DER_BLOBS_BANK)`, the clear header with `sh4der_pvrx_clear_hdr(&hdr_clear, PVR_LIST_OP_POLY)`, and the show header with `sh4der_blobs_hdr_show(&hdr_show, target, 256, 256, PVR_FILTER_BILINEAR, 0)`.

### Each frame

5. For each blob, `sh4der_blobs_quad(rec, &blob, 1.0f)`: its middle and half side in the target's pixels, its colour, and its strength in the alpha.
6. Begin a scene into the target: `pvr_scene_begin_rtt(target, 256, 256, 256)`. In its opaque list, `sh4der_pvrx_clear(&hdr_clear, 0, 0, 256, 256, 0)`, so every pixel starts at alpha 0. Every clear goes through `sh4der_pvrx_clear`: its quad never writes depth, so no blob ties with it.
7. In its translucent list, send the add header, then every blob's four records.
8. Close the list, wait for the last render to be done (`pvr_wait_render_done`), then `saved = sh4der_blobs_threshold_begin(SH4DER_BLOBS_THRESHOLD)`.
9. Finish the scene through `sh4der_pvrx_scene_finish`, wait for the render, then `sh4der_blobs_threshold_end(saved)`.
10. In the screen's translucent list, draw a quad over the place the blobs belong, textured with the target through the show header.

### Code sketch

```c
#include "sh4der_blobs.h"
#include "sh4der_pvrx.h"

static pvr_poly_hdr_t hdr_add, hdr_clear;
static sh4der_sqsend_rec_t rec[4];

void blobs_pass(pvr_ptr_t target, const sh4der_blobs_t *blob, unsigned n, unsigned threshold) {
    uint32_t saved;
    unsigned i;

    pvr_scene_begin_rtt(target, 256, 256, 256);
    pvr_list_begin(PVR_LIST_OP_POLY);   /* every pixel's alpha to 0 */
    sh4der_pvrx_clear(&hdr_clear, 0.0f, 0.0f, 256.0f, 256.0f, 0u);
    pvr_list_finish();
    pvr_list_begin(PVR_LIST_TR_POLY);
    pvr_prim(&hdr_add, sizeof hdr_add);
    for (i = 0; i < n; i++) {
        sh4der_blobs_quad(rec, &blob[i], 1.0f);
        pvr_prim(rec, sizeof rec);   /* records are the same 32 bytes as pvr_vertex_t */
    }
    pvr_list_finish();
    pvr_wait_render_done();           /* no render may run while the write setting changes */
    saved = sh4der_blobs_threshold_begin(threshold);
    sh4der_pvrx_scene_finish();
    sh4der_pvrx_wait_idle();
    sh4der_blobs_threshold_end(saved);
}
```

The LAVA POOL scene sends the quads through the store-queue sender ([Direct store-queue submit](../methods/sq-vertex-submit.md)). It draws the rim's target and the lava's in turn, one per frame, so each frame waits for one target's render instead of two; the blobs drift slowly enough that a frame between the two does not show.

## Settings

| Name | Value | What it does |
|---|---|---|
| `SH4DER_BLOBS_TEX` | `64u` | The blob texture's side in texels |
| `SH4DER_BLOBS_BANK` | `1u` | The palette bank the texture reads (256 entries a bank) |
| `SH4DER_BLOBS_STRENGTH` | `160u` | A blob's vertex alpha: a stronger blob reaches further |
| `SH4DER_BLOBS_THRESHOLD` | `128u` | Where the sum is cut. A lone blob of 160 crosses it at about a third of its half side |
| `SH4DER_BLOBS_RIM` | `96u` | Where a second target is cut for a rim |

The curves `sh4der_blobs_palette` takes:

| Curve | What it looks like |
|---|---|
| `SH4DER_BLOBS_SMOOTH` | (1 - r^2)^2: round blobs that join with smooth necks |
| `SH4DER_BLOBS_LINEAR` | 1 - r^2: wider, softer blobs that reach out and join from further away |
| `SH4DER_BLOBS_SHARP` | (1 - r^2)^4: tight blobs that join only when they nearly touch |
| `SH4DER_BLOBS_STEPS` | (1 - r^2)^2 in six steps: edges that jump from one ring to the next |

## Variants

| Variant | What changes |
|---|---|
| A rim | The same blobs into a second target at a lower threshold, drawn first in a darker flat colour (`sh4der_blobs_hdr_show` with `offset` 1: vertex colour black, the colour in the offset). A crust round lava, a bleed round ink. |
| Coloured cores | Each blob's own vertex colour: the colours add with the alphas, so where blobs pile up the colour runs hotter. |
| Swelling and sinking | Each blob's strength moves with time: a blob that grows stronger swells; one that drops under the threshold sinks out of sight and shows only in the rim. |
| Point sampled | The show header with `PVR_FILTER_NONE`: the target's pixels show as steps. |
| A window | Draw the target as a mask in front of the whole screen: slime that oozes across the glass with the scene showing through the gaps. |

## What each mistake looks like

The LAVA POOL scene has a key for each of these.

| Mistake | What you see |
|---|---|
| A threshold too low | The blobs swell and run into one pool. |
| A threshold too high | Only the cores show, and they part. |
| A strength near 255 | The sums are held at 255, so where blobs pile up the top flattens and close blobs fuse into plateaus. |
| The target point sampled on screen | Stair-steps round every edge. |
| No clear quad before the blobs | The whole target shows: every pixel's bit is 1, because KallistiOS's background counts as alpha 255. |
| The threshold left set after the render | The next render, the screen included, is written as ARGB1555 with the threshold: wrong colours everywhere. |

## Pitfalls

- **The threshold is the chip's, not the target's.** Set it with no render running, after the lists and before the finish, and put it back after the render.
- **Wait for the render, not for the TA, before the threshold.** Between the lists and the finish, wait with `pvr_wait_render_done`. A wait for the TA to be ready (`pvr_wait_ready`, `sh4der_pvrx_wait_idle`) never succeeds there, because the TA is only ready once the scene is finished: KallistiOS's wait runs out its 100 ms timeout every frame, and the scene drops to under 10 frames per second.
- **Never change the pack mode.** `sh4der_blobs_threshold_begin` writes ARGB1555 only. A 24- or 32-bit pack mode writes more bytes than a 16-bit target holds, over whatever lies next to it in video memory.
- **The palette format is the whole chip's.** Any other palette texture in the same frame must read ARGB8888 too. Rewrite a bank only while no render that reads it runs.
- **KallistiOS's background counts as alpha 255.** Its background plane leaves the chip's alpha off, and the chip then reads every background pixel as fully opaque. Clear the target to alpha 0 (`sh4der_pvrx_clear`) before the blobs, or every pixel's bit is 1.
- **Clear only through `sh4der_pvrx_clear`.** A clear quad that writes depth, at the blobs' own depth, cuts whole triangles out of the blobs: each blob shows as a half, cut straight across, because the chip puts each flat triangle's depth a unit above or below its corners' value. The helper's quad never writes depth, and a build without NDEBUG stops on a blob at under `SH4DER_PVRX_OVER_Z`.
- **The adds round.** Each add can sit one level off, so a pixel whose sum is within a few levels of the threshold may go either way; the check leaves those pixels out.
- **Turn dithering off while the target is read back.** Only the read-back needs it.

## Related

- [Voronoi Cells from the Depth Test](cells.md): the scene before it on the same disc, another pattern the PVR draws each frame in place of the SH-4.
- [Puddles](puddle.md) and [Rain Splashes](splash.md): effects whose shapes could join through this.
- [PVR Extensions](pvrx.md): the waits and the read-back.
- [PVR fixed-function hacks](../research/pvr-fixed-function-hacks.md): the research page this trick comes from.
- [Genre guide: water and weather](../start-here/genre-water-and-weather.md).
