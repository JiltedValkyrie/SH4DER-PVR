---
title: "ground (paving slab texture)"
tags: [effect, texture, procedural, load, tiling]
updated: 2026-12-06
sources: [include/sh4der_ground.h, test/ground_test.c, demo/psm/psm_dc.c, README.md "The ground texture (paving slabs)"]
---
# ground (paving slab texture)

**What you will learn:** how to make a 64 x 64 paving slab texture at load from a seed, with no file, that tiles both ways.
**For:** a programmer who needs a ground or floor texture without a file, and does not want a two-tone chequer.

## What it is

It makes a small square of stone slabs in rows, each slab with its own width and tone, a dark joint between them, and a light edge on each slab. The same seed always gives the same picture, and the picture repeats cleanly across its edges. It is made once at load from integer maths, so it needs no file.

**What it looks like:** paving of six rows of slabs (row heights 12, 10, 13, 11, 8 and 10 texels), slabs 10 to 20 texels wide, the last slab of a row taking what is left (up to 29 texels) and offset row to row so no joint runs on, each slab a little lighter or darker and warmer or cooler than the base, its top and left edge catching the light, a few broken joints, and a fine grain over all.

## Try this first

1. A `uint16_t` array of `PSM_GROUND_N * PSM_GROUND_N` (64 x 64) texels.
2. `psm_ground_slabs(px, 158, 152, 142, 1u)`: a warm grey stone, seed 1 (the walled square's values).
3. Upload it as an RGB565 texture, not twiddled, and repeat it every 3 m on the ground.

Header: [include/sh4der_ground.h](../../include/sh4der_ground.h).

## How to add it

1. **At load:** `psm_ground_slabs(uint16_t *px, int base_r, int base_g, int base_b, uint32_t seed)`. The base colour is 0 to 255 a channel; slab tones run 0.90 to 1.06 of it.
2. **Upload** `px` as a 64 x 64 RGB565 texture, not twiddled: 8,192 bytes of video memory.
3. **Draw** your ground with it, repeating (wrapping) texture coordinates. The repeat size is yours.
4. Nothing per frame: it is an ordinary texture.

## Settings

No `SH4DER_*` macros. The base colour and the seed are the arguments. `PSM_GROUND_N` (64) is the side, fixed by the row layout.

## Pitfalls

- Make it once at load, never each frame.
- It has no normal or height map: the stone look is in the colours only.
- Keep the repeat wide enough that the 64-texel tile does not read as a pattern (the walled square uses 3 m).
- Upload it not twiddled (KallistiOS: the non-twiddled RGB565 format), or the slabs scramble.

## See also

- [aolook](aolook.md) and [aomesh](aomesh.md): occlusion baked onto the same ground.
- [fakeaf](fakeaf.md): keeps a far paved floor sharp.
