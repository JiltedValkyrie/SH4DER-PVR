---
title: Camera-wrapped 3D rain, snow, and petals (sh4der_rain.h)
tags: [effect, weather, particles, sh4]
updated: 2026-12-22
sources: [include/sh4der_rain.h, test/test_rain.c]
---
# Camera-wrapped 3D rain, snow, and petals (`sh4der_rain.h`)

**What you will learn:** how to emit rain streaks, falling snow, or drifting flower petals around a moving camera with zero persistent particle array and zero extra VRAM.
**For:** anyone adding weather particles directly through `ksma_sqsend` on the Dreamcast.

## How it works

Each particle index `0..count-1` maps deterministically through an integer hash and wraps toroidally inside `[cam_pos.x ± half_xz]`, `[cam_pos.y ± height_y/2]`, `[cam_pos.z ± half_xz]`. Moving the camera anywhere in the world keeps particles uniformly dense with no per-frame simulation array or allocation.

## Recommended settings

- **Rain:** `half_xz = 1.25f`, `height_y = 5.0f`, `vel_y = -6.0f`, `streak_len = 0.18f`, `streak_width = 0.008f`, `count = 96..160`.
- **Snow / Petals:** `half_xz = 3.5f`, `height_y = 4.0f`, `vel_y = -0.8f`, `sway_amp = 0.35f`, `sway_freq = 1.5f`, `count = 128..205`.
- **Cost:** 0 KB VRAM, translucent untextured ribbons with depth write disabled.
- **Do:** draw in `PVR_LIST_TR_POLY` via `ksma_sqsend` using `sh4der_rain_cxt()`.
- **Do not:** exceed 256 particles per frame on heavy outdoor scenes.
