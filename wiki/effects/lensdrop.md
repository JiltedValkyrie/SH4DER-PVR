---
title: Screen-space lens droplets & sliding water streaks (sh4der_lensdrop.h)
tags: [effect, weather, screen, lens, sh4]
updated: 2026-12-23
sources: [include/sh4der_lensdrop.h, test/test_lensdrop.c]
---
# Screen-space lens droplets & sliding water streaks (`sh4der_lensdrop.h`)

**What you will learn:** how to place stateless screen-space water droplets with UV refraction offsets and downward sliding streaks across the camera lens with zero extra VRAM.
**For:** anyone adding rain-on-lens feedback in `PVR_LIST_TR_POLY` on the Dreamcast.

## How it works

Each droplet slot `0..count-1` maps deterministically through an integer hash to a screen X/Y origin, radius, cycle phase, and lateral refraction sign. Over each lifetime cycle the droplet fades in, holds in place, then slides downward while elongating its trailing streak and fading out. No persistent array or allocation is required.

## Recommended settings

- **Light rain / mist:** `cycle_s = 3.2f`, `hold_frac = 0.35f`, `slide_speed = 0.22f`, `refract_scale = 0.014f`, `min_radius_px = 4.0f`, `max_radius_px = 14.0f`, `count = 16..24`.
- **Heavy downpour:** `cycle_s = 2.0f`, `hold_frac = 0.20f`, `slide_speed = 0.35f`, `count = 24..32`.
- **Cost:** 0 KB extra VRAM, zero persistent droplet RAM array.
- **Do:** scale `wetness` smoothly with rain exposure and submit quads using `sh4der_lensdrop_cxt()`.
- **Do not:** exceed 32 active droplets per frame on 30 fps scenes with post-process passes.
