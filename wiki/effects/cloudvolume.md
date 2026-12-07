---
title: "Cloud deck (cloudvolume)"
tags: [effect, cloudvolume, sky, clouds]
updated: 2026-12-06
sources: [include/sh4der_cloudvolume.h, demo/cloudvolume.c, test/cloudvolume_test.c, README.md effect table]
---
# Cloud deck (cloudvolume)

![Flying through a cloud deck at sunset](../images/cloudvolume.jpg)

**What you will learn:** how to fly through a layer of lit clouds that the main processor works out and the graphics chip draws as one picture over the sky.
**For:** a programmer making a flight over and through clouds.

## What it is

The Dreamcast has a main processor (the SH-4) and a graphics chip (the PVR); see the [glossary](../glossary.md). This effect splits the work between them.

A slab of puffy heap clouds (cumulus) hangs above the world. For each pixel of a small buffer, the SH-4 follows the line of sight through the slab in steps ("ray marching"), adding up how much cloud it passes and how much sun reaches it. The PVR then draws the buffer as a texture on one rectangle (a quad) over the sky, smoothed between pixels (filtered) so it does not look blocky.

**What it looks like:** clouds sunlit on top and dark underneath, fading to a pale haze far away, and a white-out when you fly inside one. The white-out is not a separate trick: when the camera is inside a cloud, each ray adds up enough cloud close by that the picture turns white by itself.

## The parts and the choices

| Part | What it does |
|---|---|
| **Cover map** | A 2D map of where clouds are and how tall, drifting with the wind. |
| **Noise volume** | A tiling 3D noise that carves the cloud edges into puffs (`erosion`, `detail` octaves). |
| **Light** | The sun's light through the cloud: baked into the map (`light_samples` 0) or sampled along each step (1 to `SH4DER_CLOUDVOLUME_MAX_LIGHT`). |
| **Spread** | March every pixel each frame (1), half of them in a checkerboard (2), or one in four (4); the rest keep last frame's value. |
| **Smooth** | An optional softening pass that hides the jitter and spread patterns. |
| **Output** | An 8-bit paletted texture, where each pixel is an index into a table of 256 colours (`sh4der_cloudvolume_index`, `sh4der_cloudvolume_palette`), or plain RGB colours (`sh4der_cloudvolume_rgb`). |

## Try this first

1. `sh4der_cloudvolume_init(&clouds)` (the defaults: a 1,100 m deck from height 0, `steps` 16).
2. At load, `sh4der_cloudvolume_generate(&maps, seed)` and `sh4der_cloudvolume_bake(&maps, &clouds, 0, SH4DER_CLOUDVOLUME_MAP)`.
3. Each frame, march a small buffer (start at 128 x 96) with spread 2 and the smooth pass on, and draw it as a paletted texture.

Header: [include/sh4der_cloudvolume.h](../../include/sh4der_cloudvolume.h). The demo [demo/cloudvolume.c](../../demo/cloudvolume.c) has a sea under the clouds and a row of on-screen settings to try.

## How to add it

1. **Storage.** One `sh4der_cloudvolume_maps_t` (a static, or aligned memory; 66,560 B), one `sh4der_cloudvolume_frame_t`, and two w x h byte buffers (`shade`, `alpha`), plus two more if you use the smooth pass.
2. **Settings.** `sh4der_cloudvolume_init(&c)`, then change any field: `base_y`, `thickness`, `density`, `coverage` (0.05 to 0.95), `erosion` (0 to 1), `sun` (unit, toward the sun, y up), `wind`, `churn` (how fast the noise that shapes the clouds rises, in metres a second), `steps` (4 to `SH4DER_CLOUDVOLUME_MAX_STEPS`), `light_samples`, `detail` (0, 1 or 2), `jitter` (1 shifts where each ray starts by a small fixed pattern, so the march's layers do not show as bands). `sh4der_cloudvolume_valid(&c)` checks them.
3. **Maps, at load.** `sh4der_cloudvolume_generate(&maps, seed)`, then `sh4der_cloudvolume_bake(&maps, &c, 0, SH4DER_CLOUDVOLUME_MAP)`. When the sun or the coverage changes, bake the map again; you can spread this over several frames by baking a few rows each frame (`y0` to `y1`).
4. **Palette, at load.** `sh4der_cloudvolume_palette(pal)` fills the 256 ARGB colours of the table that an 8-bit paletted (PAL8) texture reads.
5. **Camera, each frame.** Fill a `sh4der_cloudvolume_view_t` (`eye`, `yaw`, `pitch`, `roll`, `tan_x`, `tan_y`), or let `sh4der_cloudvolume_path(&c, time, speed, bank, &v)` fly a ready-made path.
6. **March, each frame.** `sh4der_cloudvolume_prepare(&c, &v, time, phase, &f)` (a 0 means a bad argument: skip the frame), then `sh4der_cloudvolume_march(&maps, &f, w, h, spread, turn, shade, alpha)` with `turn` the frame number.
7. **Smooth (optional).** `sh4der_cloudvolume_smooth(shade, alpha, w, h, out_shade, out_alpha)`.
8. **Texture.** Loop over the buffer's pixels and call `sh4der_cloudvolume_index(shade, alpha, x, y)` once for each pixel, with that pixel's shade and alpha. It returns the pixel's palette index. Copy the indices into the texture in video memory, then draw one blended quad over the sky, turned by the view's `roll` (the march ignores roll).

## Settings

| Macro | Value | Meaning |
|---|---|---|
| `SH4DER_CLOUDVOLUME_MAP` | 128 | Cover map side, texels (a power of two) |
| `SH4DER_CLOUDVOLUME_NOISE` | 32 | Noise volume side (a power of two) |
| `SH4DER_CLOUDVOLUME_COARSE` | 32 | Side of the coarse map that skips empty air |
| `SH4DER_CLOUDVOLUME_MAX_STEPS` | 64 | Most march steps per ray |
| `SH4DER_CLOUDVOLUME_MAX_LIGHT` | 4 | Most light samples per march sample |
| `SH4DER_CLOUDVOLUME_BAKE_TAPS` | 40 | Map reads toward the sun per texel in the bake |
| `SH4DER_CLOUDVOLUME_TILE` | 8192 | Metres one cover map covers (64 m per texel) |
| `SH4DER_CLOUDVOLUME_THICKNESS` | 1100 | Slab height, metres |
| `SH4DER_CLOUDVOLUME_DENSITY` | 0.010 | Extinction per metre in full cloud (63 % hidden after 100 m) |
| `SH4DER_CLOUDVOLUME_COVERAGE` | 0.60 | Share of the cover map's height range that is cloud |
| `SH4DER_CLOUDVOLUME_EROSION` | 0.42 | How much the noise carves, 0 to 1 |
| `SH4DER_CLOUDVOLUME_SHADOW` | 3.0 | Light lost over a full slab height toward the sun |
| `SH4DER_CLOUDVOLUME_HAZE` | 9000 | Distance where a cloud is 63 % of the way to the haze, metres |
| `SH4DER_CLOUDVOLUME_HAZE_SHADE` | 150 | The shade far cloud fades to |
| `SH4DER_CLOUDVOLUME_NEAR` | 12 | March start, metres |
| `SH4DER_CLOUDVOLUME_FAR` | 26000 | March end, metres |
| `SH4DER_CLOUDVOLUME_STEPS` | 16 | Default march steps |
| `SH4DER_CLOUDVOLUME_GROWTH` | 28 | How many times longer the last march step is than the first |
| `SH4DER_CLOUDVOLUME_STOP` | 0.03 | The march stops when this share of light still comes through |

## Pitfalls

- **The march is where this effect spends its processor time.** Keep the buffer small, and try spread 2 or 4 before you cut the number of steps.
- **Spread and jitter leave patterns.** Turn the smooth pass on to hide them.
- **Roll is yours.** The march does not use `roll`; turn the quad by it.
- **Re-bake after a sun or coverage change**, or the light no longer matches the clouds.
- **Check your speed with the frame's counters.** They show where the march spends its steps: `rays` counts the rays that met the cloud layer, `samples` the cloud reads that went to the cover map (light samples included), `skips` the reads answered by the coarse map alone because the air there is empty, `hits` the steps that found cloud, and `noise_reads` the reads of the noise volume.

## See also

- [glow](glow.md): a screen bloom for the sun behind the clouds.
- [Budgets](../limits/budgets.md)
