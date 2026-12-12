---
title: "Procedural Paving Texture"
tags: [effect, texture, procedural, load, tiling]
updated: 2026-12-06
sources: [include/sh4der_ground.h, test/ground_test.c, demo/psm/psm_dc.c, wiki/reference.md "The ground texture (paving slabs)"]
---
# Procedural Paving Texture

**What you will learn:** how to make a 64 x 64 paving slab texture when your game loads, from a seed number and with no image file, so that it repeats seamlessly in both directions.
**For:** a programmer who needs a ground or floor texture without an image file, and wants something better than a two-colour chequer board.

## What it is

This routine (`sh4der_ground.h`) makes a small square picture of stone slabs laid in rows. Each slab has its own width and its own tone, with a dark joint between slabs and a light edge on each slab. The same seed always gives the same picture, and the picture's edges match, so it repeats cleanly when you tile it. It is made once at load using only integer maths, so you ship no file for it.

**What it looks like:** paving with six rows of slabs (the rows are 12, 10, 13, 11, 8 and 10 texels high). The slabs are 10 to 20 texels wide, and the last slab in a row takes whatever width is left (up to 29 texels). The rows are shifted against each other so that no joint runs straight on from one row into the next. Each slab is a little lighter or darker, and a little warmer or cooler, than the base colour. Its top and left edges catch the light, a few joints are broken, and a fine grain covers everything.

## Try this first

1. Make a `uint16_t` array of `PSM_GROUND_N * PSM_GROUND_N` (64 x 64) texels.
2. Call `psm_ground_slabs(px, 158, 152, 142, 1u)`. This gives a warm grey stone with seed 1, the values used by the walled square in the shadow demo (the demo program in `demo/psm`).
3. Upload it to video memory as an RGB565 texture that is not twiddled (stored row by row, see the [glossary](../glossary.md)), and repeat it every 3 m on the ground.

Header: [include/sh4der_ground.h](../../include/sh4der_ground.h).

## How to add it

1. **At load:** call `psm_ground_slabs(uint16_t *px, int base_r, int base_g, int base_b, uint32_t seed)`. The base colour is 0 to 255 in each channel. The slab tones run from 0.90 to 1.06 times the base colour.
2. **Upload** `px` as a 64 x 64 RGB565 texture that is not twiddled. It takes 8,192 bytes of video memory.
3. **Draw** your ground with it, with the texture coordinates set to repeat (wrap). You choose how large one repeat is.
4. There is nothing to do each frame: it is an ordinary texture.

## Settings

There are no `SH4DER_*` macros. The base colour and the seed are the arguments. `PSM_GROUND_N` (64) is the side of the square, and it is fixed by the row layout.

## Pitfalls

- Make the texture once at load, never every frame.
- It has no normal map or height map: the stone look comes from the colours alone.
- Make the repeat large enough that the 64-texel square does not look like an obvious pattern (the walled square in the shadow demo, `demo/psm`, uses 3 m).
- Upload it as not twiddled (in KallistiOS, the non-twiddled RGB565 format), or the slabs come out scrambled.

## See also

- [aolook](aolook.md) and [aomesh](aomesh.md): shading in corners and creases (ambient occlusion), baked onto the same ground.
- [fakeaf](fakeaf.md): keeps a far paved floor sharp.
