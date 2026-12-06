---
title: "God rays: a tutorial for beams of light from a sun, a window or a lamp"
tags: [guide, god-rays, light, sun, recipe, effect]
updated: 2026-12-06
sources: [include/sh4der_glow.h, include/sh4der_shafts.h, include/sh4der_frame.h, include/sh4der_bloom.h, README.md]
---
# God rays: a tutorial for beams of light from a sun, a window or a lamp

**What you will learn:** how to put beams of light in a Dreamcast picture: which parts make them, how to switch them on in order, and what to cut first.
**For:** a developer who wants a sun, a bright window or a lamp to throw rays through a scene, and who has not used SH4DER-PVR before.

God rays are the stripes of light you see when the sun shines past trees, through a window or from behind a cloud. There is no single "god rays" switch in this library, because the look is made of a few small effects layered together. This page tells you which ones, in what order, and when to stop. How far each part has been proven is on the [maturity page](../status/maturity.md).

## What makes the look

| Part | Plain name | What it adds | Needed? |
|---|---|---|---|
| The bright map | [Screen bloom [glow]](../effects/glow.md) | The bright parts of the frame bleed light into the dark | Yes: the rays are copies of it |
| The rays | `sh4der_glow_draw_rays` | Copies of the bright map, each scaled about the sun, one over another | Yes |
| The dark beams | [Dark shafts of light [shafts]](../effects/shafts.md) | Dark shapes (trees, pillars, window bars) cast darker copies away from the light | Optional |
| The sun itself | [Mesh bloom [bloom]](../effects/bloom.md) | A soft disc or ring round the sun, a lamp or a lens-flare ghost | Optional |
| The picture it works from | [Frame read [frame]](../effects/frame.md) | A small copy of the finished frame, read each frame, that the bloom and the shafts start from | Yes |

So "god rays" here means the bloom's ray copies, plus, if you want shade as well as light, the shafts, plus a sun disc for the source.

## Try this first

Bloom and rays, with the header's starting values:

1. `SH4DER_GLOW_THRESHOLD` 0.62f, `SH4DER_GLOW_POWER` 2, `SH4DER_GLOW_STRENGTH` 0.45f, `SH4DER_GLOW_RADIUS` 0.5f and `SH4DER_GLOW_DARKEN_MAX` 0.25f. The header starts with these for the bloom alone; the rays use their own defaults.
2. `SH4DER_GLOW_RAYS` 4 (3 to 6 looks right; 6 is the most).
3. Draw the rays only when the sun is in front of the camera, and none when it is more than `SH4DER_GLOW_SUN_EDGE` 0.25f screen heights off screen.

Add the dark shafts last, with a low strength. Their distance settings are `SH4DER_SHAFTS_NEAR` 0.25f and `SH4DER_SHAFTS_FAR` 0.9f.

## Step by step

1. **Get the frame read working.** Read the frame small each frame ([frame read](../effects/frame.md)). Nothing below works without it. Check: you can see the small map on screen.
2. **Take your own glow off the read.** Call `sh4der_frame_degain` if an eye changed the frame's gain, then `sh4der_glow_unfeed` with the arguments given in [Screen bloom [glow]](../effects/glow.md), step 2. Do this before the bloom uses the read, or the glow feeds itself and pulses. Check: a still scene does not shimmer.
3. **Bloom with no rays.** `sh4der_glow_init`, then set `g.keep = 128` (each upload moves the map half way to the new one). Each frame, after the list's wait: `map_mean = sh4der_glow_upload(&g, grid)`, then `darken = sh4der_glow_darken(sh4der_glow_mean_luma(grid, 80 * 60), map_mean, strength)`, then `sh4der_glow_draw_halo(&g, x, y, w, h, z, strength, radius, darken)` in the translucent list. Check: bright things bleed softly and the dark parts settle a little darker.
4. **Find the sun's screen point.** Turn the sun's direction through your camera into `(su, sv)`, 0 to 1 across the screen.
5. **Add the rays.** `sh4der_glow_draw_rays(&g, x, y, w, h, z, su, sv, share, rays)` over the screen rectangle, with `share` for how much of the sun is lit (0 to 1) and `rays` 3 to 6. Check: the rays point at the sun, and they die away as the sun leaves the screen.
6. **Add a sun disc (optional).** `sh4der_bloom_rings` makes a round glow with its own level for each ring. Draw it where the sun is, with your own list and blend.
7. **Add the dark shafts (optional).** Once: `sh4der_shafts_init(&gpu)` (it returns -1 when video memory is short: draw none), and `sh4der_shafts_clear(map, SH4DER_GLOW_TEX_W, SH4DER_GLOW_TEX_H)` on the RAM copy of the map. Each frame, with the light on screen: `toward = sh4der_shafts_toward(facing)`, where `facing` is the cosine between the camera's forward axis and the light. When `toward` is above 0.01, `sh4der_shafts_map(map, SH4DER_GLOW_TEX_W, grid, su, sv, sh4der_shafts_depth(strength, toward))`, with `grid` the frame read, then `sh4der_shafts_upload(&gpu, map)` outside any list. In the translucent list, after the world: `sh4der_shafts_draw(&gpu, su, sv, sh4der_shafts_scale(strength), w, h, z)`, and only in a frame where the map was made and uploaded. Keep `strength` low ([Dark shafts of light](../effects/shafts.md)). When the light leaves the view, clear the map once and draw nothing.
8. **Stop.** If it looks right at step 5, step 7 may only add a second, wrong-looking shadow. Add it only for a clear reason: trees, bars or a figure against a bright window.

## What to cut first

Every full-screen layer is real fill work, and each ray copy is up to one more such layer. Cut ray copies first (lower `SH4DER_GLOW_RAYS`), then the shafts, then the bloom itself.

## Common mistakes

- Keep anything that must not glow (a HUD) under the threshold, or draw it after the bloom.
- A `keep` of 128 stops a bright spot from pulsing.
- The unfeed reads the nearest texel where the chip drew bilinear, so it is close but not exact.
- A strong shade reads as a second, wrong shadow: keep the shafts' strength low.
- Drawing the shafts over the eye's layers or the glow. Draw them under both.

## Related

- [Screen bloom [glow]](../effects/glow.md): the setup guide for the rays and every setting.
- [Dark shafts of light [shafts]](../effects/shafts.md): the shade's settings and call order.
- [Light and glow](../start-here/genre-light-and-glow.md): the other light effects (lamps, pools, sparks).
- [What do you want to make?](../start-here/what-do-you-want.md): other looks and their effects.
