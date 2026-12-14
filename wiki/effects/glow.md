---
title: "Bloom and God Rays"
tags: [effect, glow, post]
updated: 2026-12-14
sources: [include/sh4der_glow.h, src/sh4der_glow.c, wiki/reference.md "The glow effect", wiki/reference.md "Glow tuning"]
---
# Bloom and God Rays

![God rays streaming between beams in front of the sun](../images/glow.png)

![A bright sign with screen bloom off and on](../images/glow-bloom.png)

**What you will learn:** how the screen bloom is built from a small copy of the frame, how to add god rays (streaks of light from the sun), and how to stop the glow from feeding on its own light.
**For:** a programmer who wants bright lights to bleed into the picture, or wants sun shafts.

## What it is

Bright parts of the picture bleed light into the darker parts round them, the way a bright lamp looks in a photo. The effect (glow, `sh4der_glow.h`) works from a small copy of the picture that the console reads back from the screen each frame (the [frame read](frame.md)). That copy is a grid of 80 x 60 cells. The glow keeps only the bright cells and drops the dark ones, which gives a bright map. The bright map is then laid back over the screen, soft and blurred.

**What it looks like:** lamps, neon, lava, a low sun or a white-hot blast spill a soft glow over what is round them. With rays turned on, the sun throws streaks of light across the screen.

## The parts

| Part | What it does |
|---|---|
| **Bloom** | The bright map, held in two 128 x 64 RGB565 textures, added over the screen with filtering so it looks smooth. |
| **Halo** | A 20 x 15 shrunk copy of the map, held in two 32 x 16 textures, added over the screen for a wide soft glow. `radius` sets how much of the strength goes to the halo. |
| **Darken** | A layer that multiplies the screen darker, drawn under the bloom. It is balanced so a neutral scene keeps its average brightness: the dark round a light settles a little darker, so the light stands out more. |
| **God rays** | Several copies of the map, each scaled up about the sun's place on screen. Each copy is weaker than the one before, and the rays also fade with distance from the sun. |
| **Shaft** | One copy of the map scaled about a chosen point in one big step, so its dark gaps look like shadows cast through the light. |

## Try this first

The bloom alone, with no rays:

- `SH4DER_GLOW_THRESHOLD` 0.62, `SH4DER_GLOW_POWER` 2, `SH4DER_GLOW_STRENGTH` 0.45, `SH4DER_GLOW_RADIUS` 0.5, `SH4DER_GLOW_DARKEN_MAX` 0.25.
- Set `g.keep = 128` so a bright spot does not pulse.
- To keep the glow on lights and the sun, and off walls of middling brightness, use a brightness curve that is 0 below 0.80 and then rises in a straight line: `sh4der_glow_curve(g.lut, 0.80f, 0)`. The last argument picks the shape: 0 a straight line, 1 a squared curve.

Header: [include/sh4der_glow.h](../../include/sh4der_glow.h). Guide: [what do you want](../start-here/what-do-you-want.md).

## How to add it

1. **At load:** call `sh4der_glow_init(&g)`. A return of 0 means there is not enough video memory, so draw no glow. Set `g.keep` (0 to 255): it says how much of the old map to keep each time a new one is loaded, and 128 moves the map half way to the new one. If you want your own brightness curve, call `sh4der_glow_curve(g.lut, threshold, squared)`.
2. **Every frame, after the frame read, take the glow back out of the read.** The frame you read already has last frame's glow drawn on it, and may have been brightened or darkened by the look effect's automatic eye adjustment (a gain that brightens a dark scene, as an eye does; see [look](look.md)). If you leave both in, the glow sees its own light and feeds itself. Here `h` is the frame history (`sh4der_frame_hist_t`) and `seen` is the frame that was read, both from [frame](frame.md). Here `radius` means the halo radius that the frame being read was drawn with, which may differ from this frame's radius in step 4. Do both of the calls below before step 3; their order is free, and this is the order the project's demo program uses (`demo/main.c`):
   - Call `sh4der_glow_halo(h.glow[seen], radius, &big, &small)`, with the `radius` that frame was drawn with. It gives the two weights the next call needs: `big`, the bloom's weight, and `small`, the halo's weight. (The demo works out these two weights inside its own function `bloom_unfeed` instead of calling `sh4der_glow_halo`, with the same sums for a strength and radius from 0 to 1.)
   - Call `sh4der_glow_unfeed(grid, 80, 60, g.stage, 128, g.stage_small, 32, big, small)`. `g.stage` and `g.stage_small` are the maps the last upload loaded, 128 and 32 texels to a row. Skip this call when `h.glow[seen]` is 0.
   - Call `sh4der_frame_degain(grid, 80 * 60, h.gain[seen])` to take off the frame's own gain. A gain of 1 changes nothing.
3. **Build and load the map.** There are two ways. Use one of them in a program.
   - **Blocking (simple):** `sh4der_glow_upload(&g, grid, &map_mean)`. It builds the map and its shrunk copy, copies them by PVR-DMA into the video memory textures the draw is not using, and writes the average brightness of the map now in video memory to `map_mean` (pass NULL if you do not need it). It returns 0 when both copies ended, and -1 when one was refused. It waits for the last frame's drawing to finish before it copies, because that frame reads these textures. Call it once per frame, between scenes, before the next scene begins. If a copy is refused (the [transfer queue](dmaq.md) holds the channel), the last frame's map stays on screen.
   - **Queued (the copies run in the background):** call these three, in this order, once per frame between scenes. The `_static` versions use the game's one [transfer queue](dmaq.md).
     1. `sh4der_glow_queue_poll_static(&g)` checks the queued copies. It returns 1 while they still run, so skip the next two calls for this frame. Once they have ended, the draw switches to the copies that went in. It returns 0 when both went in, and -1 when one did not.
     2. `map_mean = sh4der_glow_build(&g, grid)` builds the map and its shrunk copy in RAM, and returns the average brightness of the new map.
     3. `sh4der_glow_queue_upload_static(&g, map_mean)` puts both copies on the queue and returns at once. Each copy fills the texture the draw is not using, so the picture on screen does not change until the poll switches to the new one.

   In both ways `g.mean` holds the average brightness of the map in video memory. Pass it to step 4 as `map_mean`, so the darken matches the map the frame draws.
4. **Work out the weights:** `sh4der_glow_halo(strength, radius, &big, &small)` gives the bloom's and the halo's weights. `darken = sh4der_glow_darken(frame_mean, map_mean, strength)` gives the darken. `sh4der_glow_mean_luma` gives `frame_mean` from the grid.
5. **Draw it in the translucent list** (the list of blended polygons, see the [glossary](../glossary.md)), **after the world:** `sh4der_glow_draw_halo(&g, x, y, w, h, z, strength, radius, darken)` over the screen rectangle. It draws the darken at depth z (only when darken is above 0), the bloom (the map at weight `big`) at z + 0.25, and the halo (the shrunk copy at weight `small`) at z + 0.5. A layer whose weight is 0 is skipped.
6. **God rays (optional):** find the sun's place on screen `(su, sv)`, each 0 to 1 across the screen. Then call `sh4der_glow_draw_rays(&g, x, y, w, h, z, su, sv, share, rays)`, where `share` is how much of the sun is in view (0 to 1) and `rays` is 1 to 6. For a single shaft instead, call `sh4der_glow_draw_shaft(&g, x, y, w, h, z, au, av, scale, weight)`.
7. **At exit:** call `sh4der_glow_free(&g)`.

Every layer that covers the whole screen costs the graphics chip a full screen of pixels to fill, so count them. Add the bloom first, then the halo, then the rays. If you need to save time, cut `rays` before anything else.

## Settings

The README section "Glow tuning" has the whole table.

| Macro | Value | Meaning |
|---|---|---|
| `SH4DER_GLOW_THRESHOLD` | 0.62 | Brightness (0 to 1) where the glow starts |
| `SH4DER_GLOW_POWER` | 2 | Power of the brightness curve, a whole number from 1 to 3 |
| `SH4DER_GLOW_STRENGTH` | 0.45 | Glow at full bloom, in one draw |
| `SH4DER_GLOW_RADIUS` | 0.5 | Share of the strength that goes to the wide halo |
| `SH4DER_GLOW_DARKEN_MAX` | 0.25 | The most the darken takes off |
| `SH4DER_GLOW_RAYS` | 4 | Number of ray copies; 3 to 6 looks right, and it is clamped to 1 to 6 |
| `SH4DER_GLOW_RAY_STEP` | 0.12 | How much each ray copy is scaled up from the one before |
| `SH4DER_GLOW_RAY_WEIGHT` | 0.35 | Weight of the first copy |
| `SH4DER_GLOW_RAY_DECAY` | 0.6 | Ratio of each copy's weight to the one before |
| `SH4DER_GLOW_RAY_REACH` | 0.8 | Distance from the sun, in screen heights, where a ray has faded out |
| `SH4DER_GLOW_SUN_EDGE` | 0.25 | When the sun is this far off screen (in screen heights), draw no rays |
| `SH4DER_GLOW_MESH_X`, `_Y` | 8, 6 | Grid cells in each ray or shaft copy |

Fixed sizes: the grid is `SH4DER_GLOW_GRID_X` x `_Y` (80 x 60) inside a `SH4DER_GLOW_TEX_W` x `_H` (128 x 64) texture, and the shrunk copy is 20 x 15 inside a 32 x 16 texture. The glow's state (the `sh4der_glow_t` struct) holds 32 KB + 2 KB of RAM for building the maps (two buffers per map), and the four textures (two per map) take 32 KB and 2 KB of video memory.

## Pitfalls

- **Take the glow out of the read.** Without `sh4der_glow_unfeed` and `sh4der_frame_degain` the glow sees its own glow and feeds itself.
- **Never draw the darken without the bloom,** or the whole scene gets darker.
- **Keep the HUD out of the glow:** keep its brightness under the threshold, or draw it after the glow.
- **Draw rays only when the sun is in front of the camera.** When it is more than `SH4DER_GLOW_SUN_EDGE` off screen, draw none.
- **The first frame has no glow.** The glow is built from the previous frame's picture, and at the first frame there is no finished picture to read yet. One frame of plain scene at the start is expected, not a fault.
- **Strength above 1:** draw the bloom in several passes, each with a strength of at most 1. When the eye adjustment has closed down (a gain under 1), divide the strength by that gain.
- The graphics chip drew the glow with filtering, but taking the glow back out of the read (`sh4der_glow_unfeed`, step 2) uses the nearest texel, so the result is close rather than exact. It is good enough to stop a bright spot feeding itself.

## See also

- [Frame read](frame.md), [Mesh bloom](bloom.md) (a glow with no frame read), [Dark shafts of light](shafts.md) (the dark twin of god rays), [look](look.md) (the eye adjustment's gain)
