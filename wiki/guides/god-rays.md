---
title: "God rays: a tutorial for beams of light from a sun, a window or a lamp"
tags: [guide, god-rays, light, sun, recipe, effect]
updated: 2026-12-06
sources: [include/sh4der_glow.h, include/sh4der_shafts.h, include/sh4der_frame.h, include/sh4der_bloom.h, include/sh4der_look.h, README.md]
---
# God rays: a tutorial for beams of light from a sun, a window or a lamp

**What you will learn:** how to put beams of light in a Dreamcast picture: which parts make them, how to switch them on in order, and what to cut first.
**For:** a developer who wants a sun, a bright window or a lamp to throw rays through a scene, and who has not used SH4DER-PVR before.

God rays are the stripes of light you see when the sun shines past trees, through a window or from behind a cloud. There is no single "god rays" switch in this library, because the look is made of a few small effects layered together. This page tells you which ones, in what order, and when to stop. The [maturity page](../status/maturity.md) keeps track of the state of each part.

Two terms used below. A "frame read" is a grid of sample points taken from the finished picture on screen, which the program reads back. It is not a copy of every pixel. A "screen height" is a distance measured in units of the screen's height, so 0.25 means a quarter of the way up or down the screen.

## What makes the look

| Part | Plain name | What it adds | Needed? |
|---|---|---|---|
| The bright map | [Screen bloom [glow]](../effects/glow.md) | A small map of the frame's bright parts; they bleed light into the dark | Yes: the rays are copies of it |
| The rays | `sh4der_glow_draw_rays` | Copies of the bright map, each scaled about the sun's screen position and drawn one over another | Yes |
| The dark beams | [Dark shafts of light [shafts]](../effects/shafts.md) | Dark shapes (trees, pillars, window bars) cast a darker copy of themselves, pushed away from the light, which reads as streaks | Optional |
| The sun itself | [Mesh bloom [bloom]](../effects/bloom.md) | A soft disc or ring round the sun, a lamp or a lens-flare ghost (a faint spot of light that a camera lens makes) | Optional |
| The picture it works from | [Frame read [frame]](../effects/frame.md) | A grid of sample points taken from the finished frame, read back every frame, which the bloom and the shafts start from | Yes |

So "god rays" here means the bloom's ray copies. If you want shade as well as light, add the dark shafts. For a visible source, add a sun disc.

## Try this first

Start with the bloom and the rays, using the header's starting values.

1. Set the bloom. These are the starting values in `include/sh4der_glow.h` for the bloom alone; the rays have their own settings in step 2.

   | Setting | Value | What it does |
   |---|---|---|
   | `SH4DER_GLOW_THRESHOLD` | 0.62f | The brightness (0 to 1) where the glow starts. Darker parts give none. |
   | `SH4DER_GLOW_POWER` | 2 | The curve of the glow above the threshold. A whole number from 1 to 3; a higher number keeps only the brightest parts. |
   | `SH4DER_GLOW_STRENGTH` | 0.45f | How strong the glow is at full bloom, for one draw (0 to 1). |
   | `SH4DER_GLOW_RADIUS` | 0.5f | The share of the strength that goes to the wide, soft halo. |
   | `SH4DER_GLOW_DARKEN_MAX` | 0.25f | The most the darkening layer may take off. That layer keeps the picture's overall brightness steady. |

2. Set the rays and where they stop.

   | Setting | Value | What it does |
   |---|---|---|
   | `SH4DER_GLOW_RAYS` | 4 | How many ray copies to draw. 3 to 6 looks right, and 6 is the most. |
   | `SH4DER_GLOW_SUN_EDGE` | 0.25f | How far the sun may be off screen, in screen heights, before no rays are drawn. |

3. Draw the rays only when the sun is in front of the camera. Draw none when the sun is more than `SH4DER_GLOW_SUN_EDGE` off screen.
4. Add the dark shafts last, at a low strength. Their distances are in the table below.

   | Setting | Value | What it does |
   |---|---|---|
   | `SH4DER_SHAFTS_NEAR` | 0.25f | Within this distance of the light on screen (in screen heights) the shafts are at full strength. |
   | `SH4DER_SHAFTS_FAR` | 0.9f | From this distance away from the light, there are no shafts. |

## Step by step

1. **Get the frame read working.** Read a grid of sample points from the frame every frame ([frame read](../effects/frame.md)). Nothing below works without it. Check: you can see the small map on screen.
2. **Take your own glow off the read.** If an exposure effect changed the frame's gain, call `sh4der_frame_degain` first. Then call `sh4der_glow_unfeed` with the arguments given in [Screen bloom [glow]](../effects/glow.md), step 2. Do this before the bloom uses the read. Otherwise the glow feeds on itself and pulses. Check: a still scene does not shimmer.
3. **Bloom with no rays.** Do these in order.
   1. Call `sh4der_glow_init`.
   2. Set `g.keep = 128`, so that each upload moves the map half way to the new one.
   3. Each frame, after the wait for the list (the pause until the graphics chip has finished drawing the list), call `map_mean = sh4der_glow_upload(&g, grid)`. `grid` is the frame read from step 1.
   4. Then call `darken = sh4der_glow_darken(sh4der_glow_mean_luma(grid, 80 * 60), map_mean, strength)`.
   5. Then, in the translucent list (the list of polygons that blend with what is behind them), call `sh4der_glow_draw_halo(&g, x, y, w, h, z, strength, radius, darken)`.

   Check: bright things bleed softly and the dark parts settle a little darker.
4. **Find the sun's screen point.** Transform the sun's direction through your camera to get its screen position `(su, sv)`, each running from 0 to 1 across the screen.
5. **Add the rays.** Call `sh4der_glow_draw_rays(&g, x, y, w, h, z, su, sv, share, rays)` over the screen rectangle. `share` is how much of the sun is visible (0 to 1), and `rays` is the number of copies, 3 to 6. Check: the rays point at the sun, and they die away as the sun leaves the screen.
6. **Add a sun disc (optional).** `sh4der_bloom_rings` makes a round glow, with its own brightness for each ring. Draw it where the sun is, using your own polygon list (one of the lists of polygons the graphics chip draws, such as the translucent list) and blend mode.
7. **Add the dark shafts (optional).**
   1. Once, at load: call `sh4der_shafts_init(&gpu)`. It returns -1 when video memory is short, and then you draw no shafts.
   2. Once, at load: call `sh4der_shafts_clear(map, SH4DER_GLOW_TEX_W, SH4DER_GLOW_TEX_H)` on the copy of the map in RAM.
   3. Each frame, while the light is on screen: call `toward = sh4der_shafts_toward(facing)`. `facing` is the cosine of the angle between the camera's forward direction and the light. `toward` is how far the camera has turned to the light, from 0 to 1.
   4. When `toward` is above 0.01, call `sh4der_shafts_map(map, SH4DER_GLOW_TEX_W, grid, su, sv, sh4der_shafts_depth(strength, toward))`. `grid` is the frame read. The 0.01 is this guide's cut-off, not a setting in the header: the cast is scaled by `toward`, so below that value there is almost nothing to draw.
   5. Call `sh4der_shafts_upload(&gpu, map)`, outside any polygon list.
   6. In the translucent list, after the world, call `sh4der_shafts_draw(&gpu, su, sv, sh4der_shafts_scale(strength), w, h, z)`. Do this only in a frame where the map was made and uploaded.
   7. Keep `strength` low ([Dark shafts of light](../effects/shafts.md)).
   8. When the light leaves the view, clear the map once and draw no shafts.
8. **Stop.** If the picture already looks right after step 5, step 7 may only add a second, wrong-looking shadow. Add the shafts only for a clear reason, such as trees, bars or a figure against a bright window.

## What to cut first

Every full-screen layer costs real drawing time, and each ray copy can be one more such layer. Cut in this order:

1. Ray copies (lower `SH4DER_GLOW_RAYS`).
2. The dark shafts.
3. The bloom itself.

## Common mistakes

- Keep anything that must not glow (such as a HUD) under the bloom's brightness threshold, or draw it after the bloom.
- Setting `keep` to 128 stops a bright spot from pulsing.
- `sh4der_glow_unfeed` (step 2, the call that takes the glow back off the read) reads the nearest texel where the graphics chip drew with bilinear filtering, so its result is close but not exact.
- A strong dark shaft looks like a second, wrong shadow. Keep the shafts' strength low.
- Drawing the shafts over the exposure layers (the full-screen layers that set the picture's brightness, from `include/sh4der_look.h`) or the glow. Draw them under both.

## Related

- [Screen bloom [glow]](../effects/glow.md): the setup guide for the rays, with every setting.
- [Dark shafts of light [shafts]](../effects/shafts.md): the shafts' settings and call order.
- [Light and glow](../start-here/genre-light-and-glow.md): the other light effects (lamps, pools, sparks).
- [What do you want to make?](../start-here/what-do-you-want.md): other looks and their effects.
