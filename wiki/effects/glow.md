---
title: "Screen bloom [glow]: light from the bright parts, and god rays"
tags: [effect, glow, post]
updated: 2026-12-06
sources: [include/sh4der_glow.h, src/sh4der_glow.c, README.md "The glow effect", README.md "Glow tuning"]
---
# Screen bloom [glow]: light from the bright parts, and god rays

**What you will learn:** how the screen bloom is built from a small map of the frame, how to add god rays, and how to stop the glow feeding itself.
**For:** a programmer who wants bright lights to bleed into the picture, or sun shafts.

## What it is

Bright parts of the picture bleed light into the darker parts round them, the way a bright lamp looks in a photo. It works from a small copy of the picture that the console reads back each frame (a [frame read](frame.md)): the 80 x 60 grid of the frame, where dark cells die and bright ones stay ("darks die, brights stay"). That bright map is laid back over the screen, soft and blurred.

**What it looks like:** lamps, neon, lava, a low sun or a white-hot blast spill a soft glow over what is round them; with rays on, the sun throws streaks of light across the screen.

## The parts

| Part | What it does |
|---|---|
| **Bloom** | The bright map (in a 128 x 64 RGB565 texture) added over the screen, filtered. |
| **Halo** | A 20 x 15 shrink of the map (in a 32 x 16 texture) added over the screen for a wide soft glow. `radius` sets how much of the strength goes to it. |
| **Darken** | A multiply under the bloom, balanced so a neutral scene keeps its mean brightness: the dark round a light settles a little darker, so the light stands out. |
| **God rays** | Copies of the map, each scaled about the sun's place on screen, with weights that fall off copy to copy and with distance from the sun. |
| **Shaft** | One copy of the map scaled about an anchor in one big step, so its dark gaps read as shadows cast through the light. |

## Try this first

The bloom alone, no rays:

- `SH4DER_GLOW_THRESHOLD` 0.62, `SH4DER_GLOW_POWER` 2, `SH4DER_GLOW_STRENGTH` 0.45, `SH4DER_GLOW_RADIUS` 0.5, `SH4DER_GLOW_DARKEN_MAX` 0.25.
- `g.keep = 128` so a bright spot does not pulse.
- To keep the glow to lights and the sun instead of mid-bright walls, use the straight ramp from 0.80: `sh4der_glow_curve(g.lut, 0.80f, 0)`.

Header: [include/sh4der_glow.h](../../include/sh4der_glow.h). Guide: [what do you want](../start-here/what-do-you-want.md).

## How to add it

1. **Load:** `sh4der_glow_init(&g)`. A return of 0 means not enough video memory: draw no glow. Set `g.keep` (0 to 255; 128 moves the map half way to the new one each upload). Optionally `sh4der_glow_curve(g.lut, threshold, squared)` for your own curve.
2. **Each frame, after the frame read** (`h` is the frame history, `sh4der_frame_hist_t`, and `seen` the frame that was read, both from [frame](frame.md); `radius` is the halo radius you pass to `sh4der_glow_halo` in step 4): take the glow and the gain the read frame carried off the grid, or the glow feeds itself. The header asks for both before step 3 and does not fix their order; this is the order the demo disc uses (`demo/main.c`):
   - `sh4der_glow_halo(h.glow[seen], radius, &big, &small)`, with `radius` the one that frame was drawn with: the weights the unfeed needs. (The demo works these two weights out inside its own `bloom_unfeed` instead of calling `sh4der_glow_halo`, with the same sums for a strength and radius from 0 to 1.)
   - `sh4der_glow_unfeed(grid, 80, 60, g.stage, 128, g.stage_small, 32, big, small)`, where `g.stage` and `g.stage_small` are the maps the last upload loaded (128 and 32 texels a row). Skip it when `h.glow[seen]` is 0.
   - `sh4der_frame_degain(grid, 80 * 60, h.gain[seen])`: the frame's own gain (a gain of 1 changes nothing).
3. `map_mean = sh4der_glow_upload(&g, grid)`: builds the map and the shrink and loads them. It returns the map's mean brightness. Call it once a frame, after the list's wait (`sh4der_glow.h`).
4. `sh4der_glow_halo(strength, radius, &big, &small)` gives the two weights; `darken = sh4der_glow_darken(frame_mean, map_mean, strength)` the darken (`sh4der_glow_mean_luma` gives `frame_mean` from the grid).
5. **In the translucent list, after the world:** `sh4der_glow_draw_halo(&g, x, y, w, h, z, strength, radius, darken)` over the screen rectangle. It draws the darken at z (only when darken > 0), the bloom (the map at weight big) at z + 0.25, and the halo (the shrink at weight small) at z + 0.5; a layer at weight 0 is skipped.
6. **God rays (optional):** find the sun's screen point `(su, sv)`, 0 to 1 across the screen, then `sh4der_glow_draw_rays(&g, x, y, w, h, z, su, sv, share, rays)`, `share` how much of the sun is lit (0 to 1), `rays` 1 to 6. Or one shaft: `sh4der_glow_draw_shaft(&g, x, y, w, h, z, au, av, scale, weight)`.
7. **Exit:** `sh4der_glow_free(&g)`.

Each full-screen layer adds fill: count them. Bloom first, then halo, then rays; cut `rays` before anything else.

## Settings

README "Glow tuning" has the whole table.

| Macro | Value | Meaning |
|---|---|---|
| `SH4DER_GLOW_THRESHOLD` | 0.62 | Brightness (0 to 1) where the glow starts |
| `SH4DER_GLOW_POWER` | 2 | Curve power, whole, 1 to 3 |
| `SH4DER_GLOW_STRENGTH` | 0.45 | Glow at full bloom, one draw |
| `SH4DER_GLOW_RADIUS` | 0.5 | Share of the strength on the wide halo |
| `SH4DER_GLOW_DARKEN_MAX` | 0.25 | Most the darken takes off |
| `SH4DER_GLOW_RAYS` | 4 | Ray copies; 3 to 6 looks right, clamped to 1 to 6 |
| `SH4DER_GLOW_RAY_STEP` | 0.12 | Scale step per ray copy |
| `SH4DER_GLOW_RAY_WEIGHT` | 0.35 | First copy's weight |
| `SH4DER_GLOW_RAY_DECAY` | 0.6 | Weight ratio from one copy to the next |
| `SH4DER_GLOW_RAY_REACH` | 0.8 | Distance from the sun, in screen heights, where a ray is gone |
| `SH4DER_GLOW_SUN_EDGE` | 0.25 | Sun this far off screen (screen heights): no rays |
| `SH4DER_GLOW_MESH_X`, `_Y` | 8, 6 | Cells of a ray or shaft copy |

Fixed: the grid is `SH4DER_GLOW_GRID_X` x `_Y` (80 x 60) in a `SH4DER_GLOW_TEX_W` x `_H` (128 x 64) texture; the shrink 20 x 15 in 32 x 16. The record holds 16 KB + 1 KB of RAM staging and the two textures in video memory (16 KB and 1 KB).

## Pitfalls

- **Unfeed the read.** Without `sh4der_glow_unfeed` and `sh4der_frame_degain` the glow sees its own glow and feeds itself.
- **Never draw the darken without the bloom,** or the whole scene gets darker.
- **Keep the HUD out:** keep it under the threshold, or draw it after the glow.
- **Rays only with the sun in front of the camera.** When it is more than `SH4DER_GLOW_SUN_EDGE` off screen, draw none.
- **Strength above 1:** draw the bloom in passes of at most 1 each. When an eye has closed down (gain under 1), divide the strength by that gain.
- The unfeed takes the nearest texel where the PVR drew filtered, so it is close, not exact; good enough to stop a bright spot feeding itself.

## See also

- [Frame read](frame.md), [Mesh bloom](bloom.md) (a glow with no frame read), [Dark shafts of light](shafts.md) (the dark twin), [look](look.md) (the eye's gain)
