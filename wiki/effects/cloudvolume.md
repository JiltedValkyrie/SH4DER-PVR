---
title: "Cloud deck (cloudvolume)"
tags: [effect, cloudvolume, sky, clouds]
updated: 2026-12-06
sources: [include/sh4der_cloudvolume.h, demo/cloudvolume.c, test/cloudvolume_test.c, README.md effect table]
---
# Cloud deck (cloudvolume)

**What you will learn:** how to fly through a layer of lit clouds that the SH-4 works out and the PVR draws as one picture over the sky.
**For:** a programmer making a flight over and through clouds.

## What it is

A slab of puffy heap clouds (cumulus) hangs above the world. For each pixel of a small buffer, the SH-4 follows the line of sight through the slab in steps ("ray marching"), adding up how much cloud it passes and how much sun reaches it. The buffer is then drawn as one filtered quad over the sky.

**What it looks like:** clouds sunlit on top and dark underneath, fading to a pale haze far away, and a white-out when you fly inside one. The white-out comes from the march itself, so the fly-through is real.

## The parts and the choices

| Part | What it does |
|---|---|
| **Cover map** | A 2D map of where clouds are and how tall, drifting with the wind. |
| **Noise volume** | A tiling 3D noise that carves the cloud edges into puffs (`erosion`, `detail` octaves). |
| **Light** | The sun's light through the cloud: baked into the map (`light_samples` 0) or sampled along each step (1 to `SH4DER_CLOUDVOLUME_MAX_LIGHT`). |
| **Spread** | March every pixel each frame (1), half of them in a checkerboard (2), or one in four (4); the rest keep last frame's value. |
| **Smooth** | An optional softening pass that hides the jitter and spread patterns. |
| **Output** | An 8-bit paletted texture (`sh4der_cloudvolume_index`, `sh4der_cloudvolume_palette`) or RGB colours (`sh4der_cloudvolume_rgb`). |

## Try this first

1. `sh4der_cloudvolume_init(&clouds)` (the defaults: a 1,100 m deck from height 0, `steps` 16).
2. At load, `sh4der_cloudvolume_generate(&maps, seed)` and `sh4der_cloudvolume_bake(&maps, &clouds, 0, SH4DER_CLOUDVOLUME_MAP)`.
3. Each frame, march a small buffer (start at 128 x 96) with spread 2 and the smooth pass on, and draw it as a paletted texture.

Header: [include/sh4der_cloudvolume.h](../../include/sh4der_cloudvolume.h). The demo [demo/cloudvolume.c](../../demo/cloudvolume.c) has a sea under the clouds and a row of on-screen settings to try.

## How to add it

1. **Storage.** One `sh4der_cloudvolume_maps_t` (static or aligned; 66,560 B), one `sh4der_cloudvolume_frame_t`, and two w x h byte buffers (`shade`, `alpha`), plus two more if you use the smooth pass.
2. **Settings.** `sh4der_cloudvolume_init(&c)`, then change any field: `base_y`, `thickness`, `density`, `coverage` (0.05 to 0.95), `erosion` (0 to 1), `sun` (unit, toward the sun, y up), `wind`, `churn`, `steps` (4 to `SH4DER_CLOUDVOLUME_MAX_STEPS`), `light_samples`, `detail` (0, 1 or 2), `jitter`. `sh4der_cloudvolume_valid(&c)` checks them.
3. **Maps, at load.** `sh4der_cloudvolume_generate(&maps, seed)`, then `sh4der_cloudvolume_bake(&maps, &c, 0, SH4DER_CLOUDVOLUME_MAP)`. When the sun or the coverage changes, bake again a few rows a frame (`y0`, `y1`).
4. **Palette, at load.** `sh4der_cloudvolume_palette(pal)` fills 256 ARGB entries for a PAL8 texture.
5. **Camera, each frame.** Fill a `sh4der_cloudvolume_view_t` (`eye`, `yaw`, `pitch`, `roll`, `tan_x`, `tan_y`), or let `sh4der_cloudvolume_path(&c, time, speed, bank, &v)` fly a ready-made path.
6. **March, each frame.** `sh4der_cloudvolume_prepare(&c, &v, time, phase, &f)` (a 0 means a bad argument: skip the frame), then `sh4der_cloudvolume_march(&maps, &f, w, h, spread, turn, shade, alpha)` with `turn` the frame number.
7. **Smooth (optional).** `sh4der_cloudvolume_smooth(shade, alpha, w, h, out_shade, out_alpha)`.
8. **Texture.** In a loop over the buffer's pixels, call `sh4der_cloudvolume_index(shade, alpha, x, y)` once per pixel with that pixel's shade and alpha; it returns the PAL8 index; upload it, then draw one blended quad over the sky, turned by the view's `roll` (the march ignores roll).

## Settings

| Macro | Value | Meaning |
|---|---|---|
| `SH4DER_CLOUDVOLUME_MAP` | 128 | Cover map side, texels (a power of two) |
| `SH4DER_CLOUDVOLUME_NOISE` | 32 | Noise volume side (a power of two) |
| `SH4DER_CLOUDVOLUME_COARSE` | 32 | Side of the coarse map that skips empty air |
| `SH4DER_CLOUDVOLUME_MAX_STEPS` | 64 | Most march steps a ray |
| `SH4DER_CLOUDVOLUME_MAX_LIGHT` | 4 | Most light samples a march sample |
| `SH4DER_CLOUDVOLUME_BAKE_TAPS` | 40 | Map reads toward the sun a texel in the bake |
| `SH4DER_CLOUDVOLUME_TILE` | 8192 | Metres one cover map covers (64 m a texel) |
| `SH4DER_CLOUDVOLUME_THICKNESS` | 1100 | Slab height, metres |
| `SH4DER_CLOUDVOLUME_DENSITY` | 0.010 | Extinction a metre in full cloud (63 % hidden after 100 m) |
| `SH4DER_CLOUDVOLUME_COVERAGE` | 0.60 | Share of the cover map's height range that is cloud |
| `SH4DER_CLOUDVOLUME_EROSION` | 0.42 | How much the noise carves, 0 to 1 |
| `SH4DER_CLOUDVOLUME_SHADOW` | 3.0 | Light lost over a full slab height toward the sun |
| `SH4DER_CLOUDVOLUME_HAZE` | 9000 | Distance where a cloud is 63 % of the way to the haze, metres |
| `SH4DER_CLOUDVOLUME_HAZE_SHADE` | 150 | The shade far cloud fades to |
| `SH4DER_CLOUDVOLUME_NEAR` | 12 | March start, metres |
| `SH4DER_CLOUDVOLUME_FAR` | 26000 | March end, metres |
| `SH4DER_CLOUDVOLUME_STEPS` | 16 | Default march steps |
| `SH4DER_CLOUDVOLUME_GROWTH` | 28 | Last step length over the first |
| `SH4DER_CLOUDVOLUME_STOP` | 0.03 | The march stops when this share of light still comes through |

## Pitfalls

- **The march is this effect's CPU cost.** Keep the buffer small, and use spread 2 or 4 before cutting steps.
- **Spread and jitter leave patterns.** Turn the smooth pass on to hide them.
- **Roll is yours.** The march does not use `roll`; turn the quad by it.
- **Re-bake after a sun or coverage change**, or the light no longer matches the clouds.
- **Check your speed with the frame's counters** (`rays`, `samples`, `skips`, `hits`, `noise_reads`): they show where the march spends its steps.

## See also

- [glow](glow.md): a screen bloom for the sun behind the clouds.
- [Budgets](../limits/budgets.md)
