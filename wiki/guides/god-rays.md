---
title: "God rays: a tutorial for beams of light from a sun, a window or a lamp"
tags: [guide, god-rays, light, sun, recipe, effect]
updated: 2026-11-30
sources: [include/sh4der_glow.h, include/sh4der_shafts.h, include/sh4der_frame.h, include/sh4der_bloom.h, wiki/effects/glow.md, wiki/effects/shafts.md, wiki/effects/bloom.md, wiki/effects/frame.md, README.md]
---
# God rays: a tutorial for beams of light from a sun, a window or a lamp

**What you will learn:** how to put beams of light in a Dreamcast picture: which parts make them, how to switch them on in order, what each part costs, and what to cut first.
**For:** a developer who wants a sun, a bright window or a lamp to throw rays through a scene, and who has not used SH4DER-PVR before.

**Status tags.** **MEASURED** means a ledger row backs the number. **ADVISED** means a value from a header's RECOMMENDED block or the README tuning table. **ESTIMATE** means worked out from a measured figure of a different thing. A number with no tag is not a result.

> **In plain words.** God rays are the stripes of light you see when the sun shines past trees, through a window or from behind a cloud. There is no single "god rays" switch in this library, because the look is made of a few small effects layered together. This page tells you which ones, in what order, and how to stop when it looks right.

Halo: Dreamcast Evolved uses god rays built this way (the owner's report; the game is not part of this repository).

## What makes the look

| Part | Plain name | What it adds | Needed? |
|---|---|---|---|
| The bright map | [Screen bloom [glow]](../effects/glow.md) | The bright parts of the frame bleed light into the dark | Yes: the rays are copies of it |
| The rays | Screen bloom's `sh4der_glow_draw_rays` | The beams: copies of the bright map, each scaled about the sun, one over another | Yes |
| The dark beams | [Dark shafts of light [shafts]](../effects/shafts.md) | Dark shapes (trees, pillars, window bars) cast darker copies away from the light | Optional |
| The sun itself | [Glow halo [bloom]](../effects/bloom.md) | A soft disc or ring round the sun, a lamp or a lens-flare ghost | Optional |
| The picture it works from | [Frame read [frame]](../effects/frame.md) | A small copy of the finished frame, read back each frame, that the bloom and the shafts start from | Yes |

So "god rays" here means the bloom's ray copies, plus, if you want shade as well as light, the shafts, plus a sun disc for the source.

## Try this first

Bloom with rays only. Use the header's own starting values (ADVISED, include/sh4der_glow.h):

1. Threshold `SH4DER_GLOW_THRESHOLD` 0.62, power `SH4DER_GLOW_POWER` 2.
2. Rays `SH4DER_GLOW_RAYS` 4 (3 to 6 looks right; 6 is the most).
3. Draw the rays only when the sun is in front of the camera, and none when it is more than `SH4DER_GLOW_SUN_EDGE` (0.25 screen heights) off screen.

Add the dark shafts last, with strength 0.50 (useful range 0.25 to 3.00, off by default; ADVISED, include/sh4der_shafts.h).

## Step by step

1. **Get the frame read working.** Read the frame small each frame ([Frame read](../effects/frame.md)). Nothing below works without it. Check: you can see the small map on screen.
2. **Take your own glow off the read.** Call `sh4der_glow_unfeed` and `sh4der_frame_degain` before the bloom uses the read, or the glow feeds itself and pulses. Check: a still scene does not shimmer.
3. **Bloom with no rays.** `sh4der_glow_init`, then each frame `sh4der_glow_upload` (it returns the map's mean) and `sh4der_glow_draw_halo`. Check: bright things bleed softly and the dark parts settle a little darker.
4. **Find the sun's screen point.** Turn the sun's direction through your camera into `(su, sv)`, 0 to 1 across the screen.
5. **Add the rays.** `sh4der_glow_draw_rays` over the screen rectangle with `(su, sv)`, `share` for how much of the sun is lit (0 to 1) and `rays` 3 to 6. Check: the rays point at the sun, and they die away as the sun leaves the screen.
6. **Add a sun disc (optional).** `sh4der_bloom_rings` makes a round glow with its own level per ring. Draw it where the sun is, with your own list and blend.
7. **Add the dark shafts (optional).** Each frame `sh4der_shafts_map`, `sh4der_shafts_upload`, `sh4der_shafts_draw`, with the light's screen point. When the light leaves the view, clear the map once and draw nothing.
8. **Stop.** If it looks right at step 5, step 7 may only add a second, wrong-looking shadow. Add it only for a clear reason: trees, bars or a figure against a bright window.

## What it costs

Every full-screen layer costs the PVR about 3.1 ms at 640 x 480 (MEASURED, one console, 2026-11-25; PVR-002, [PVR ledger](../hardware/ledger-pvr.md)). The glow's own layers (the bright map, its shrink and the darken) are each about that (ESTIMATE). **Each ray copy is up to one more such layer** (ESTIMATE; `SH4DER_GLOW_RAYS` 4). The shafts are one mesh of 8 x 6 cells on the PVR plus a distance and a smooth step per cell on the SH-4; its map and texture are the glow's size. No time for the rays or the shafts is measured on a console. Count your layers and cut copies first.

## Pitfalls

- Keep anything that must not glow (a HUD) under the threshold, or draw it after the bloom.
- `keep` at 128 stops a bright spot from pulsing.
- The unfeed reads the nearest texel where the PVR drew bilinear, so it is an estimate.
- A strong shade reads as a second, wrong shadow: keep the shafts' strength low.
- Draw the shafts under the eye's layers and the glow (the demo disc: z 425).

## Where to go next

- [Screen bloom [glow]](../effects/glow.md): the setup guide for the rays and every setting.
- [Dark shafts of light [shafts]](../effects/shafts.md): the shade's settings and call order.
- [Light and glow](../start-here/genre-light-and-glow.md): the other light effects (lamps, pools, sparks).
- [What do you want to make?](../start-here/what-do-you-want.md): other looks and their effects.
