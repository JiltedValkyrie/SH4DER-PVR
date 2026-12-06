---
title: "fakeaf (fake anisotropic filtering)"
tags: [effect, filter, texture, mip, bias, floor]
updated: 2026-12-06
sources: [include/sh4der_fakeaf.h, test/fakeaf_test.c, demo/psm/fakeaf.h, README.md "The fakeaf effect"]
---
# fakeaf (fake anisotropic filtering)

**What you will learn:** why a long floor goes blurry in the distance, and two ways to keep it sharp, a cheap one and a costlier one.
**For:** a programmer with a floor, road or corridor that smears when seen at a low angle.

## What it is

The PVR picks one mip level (one size of the texture) for each pixel, from the bigger of the two ways the texture is squeezed. Look along a floor and the texture is squeezed a lot along the view and hardly at all across it. The PVR picks the level for the bigger squeeze, the coarser and blurrier one, so the floor is too soft across the view. Real anisotropic filtering fixes this in hardware; the PVR has none, so this library fakes it.

**What to look for:** a far floor whose tile lines and cracks stay readable instead of smearing. Judge it by eye on your own floor, bias on and off.

## The two variants

| Variant | What it does | What it adds |
|---|---|---|
| **Bias** (start here) | Gives each floor polygon a mip bias from how steeply it is seen: a polygon facing you keeps its normal level, a grazing one gets a sharper level. | One number per polygon, and the polygons batched by that number. No extra pass. |
| **Ranges** | Cuts the floor into bands by distance. Band 0 uses the base texture; each band after the first uses a copy of the texture squashed along the view, so it is sharp across and filtered along. Bands fade into each other. | Texture copies in video memory, a cut mesh, and a second translucent draw inside each fade zone. |

## Try this first

1. For each floor polygon, take `ndv` = |the polygon's normal . the direction to the eye| (1 facing you, 0 edge on).
2. `code = faf_bias_code(ndv, 1.0f, 1)`.
3. Sort the polygons by code. Compile one polygon header for each code, with that code as the header's mip bias, and draw each batch under its header.

`FAF_BIAS_NONE` (4) means a bias of 1.00, no change. A code under 4 is sharper.

Header: [include/sh4der_fakeaf.h](../../include/sh4der_fakeaf.h).

## How to add it

### Bias

1. Compile up to four headers at load, one for each code from `least` to `FAF_BIAS_NONE` (KallistiOS: `cxt.txr.mipmap_bias = (pvr_mip_bias_t)code;` before `pvr_poly_compile`; the code is KallistiOS's bias value as it is, as `demo/psm/corr/corr_spike.c` does).
2. Every frame, for each floor polygon: `faf_bias_code(ndv, strength, least)`.
   - `strength` 0 to 1: how much sharper a grazing polygon gets. 1 is the full amount.
   - `least` 1 to 4: the sharpest code allowed. Too sharp and the floor shimmers along the view.
3. Draw the polygons batch by batch, one header each.

The bias is `1 - strength x (1 - sqrt(ndv))`, rounded to quarters (the code is the bias x 4). The square root is a choice, not a law: tune `strength` by eye.

### Ranges (only if the bias is not enough)

1. At load, make the table: `faf_table_default(t)`, or `faf_table_from(t, n, focal, eye_h, texels_m, share)` from your floor's own numbers (focal length in pixels, eye height, texels a metre). Check it with `faf_table_ok(t, n)`.
2. At load, for each range above 0: `faf_stretch_bytes(w, h, shifts)`, called once with the highest shift, tells you how much video memory all the copies need; then `faf_stretch(src, w, h, shift, dst)` makes the copy (source RGB565, rows in order, not twiddled). Upload each copy as its own texture.
3. Every frame, cut each long floor quad at the fade zones: `faf_edges(t, n, edge)` once, then `faf_cuts(edge, ne, d0, d1, s)` per quad.
4. For each piece: `faf_piece(t, n, dist, &opaque, &blend)` says which copy draws it opaque and which (if any) draws over it translucent. The translucent copy's vertex alpha is `faf_alpha(&t[opaque], dist)`, with `opaque` the range drawn opaque.

## Settings

The default table (`faf_table_default`), for an eye about 1.6 m above the floor. These are starting values to tune by eye:

| Range | From (m) | Ramp (m) | Bias code | Source shift |
|---|---|---|---|---|
| 0 | 0 | 0 | 4 | 0 (the base texture) |
| 1 | 6 | 2 | 3 | 1 |
| 2 | 14 | 4 | 2 | 2 |
| 3 | 30 | 8 | 2 | 3 |

Fixed in the header: `FAF_RANGES_MAX` 4, `FAF_BIAS_NONE` 4.

## Pitfalls

- **Start with the bias.** It adds no pass, only batching. The ranges cost video memory and a cut mesh.
- **Leave facing polygons alone.** Only polygons seen at a low angle need a sharper bias; walls facing you keep code 4.
- **Keep one range to about a doubling of distance.** A stretched copy has no mip levels (PVR mip maps must be square), so a range that covers too much distance is undersampled.
- **Use `faf_table_from` for your floor; the default table is only a starting guess.** The squeeze grows with the square of the distance, so `faf_table_from` puts the range edges about 1.4 times apart (where the floor has 2, 4 and 8 texels a pixel along the view).
- **A sharper bias makes the PVR work harder.** Check your frame time with it on and off.

## See also

- [ramp](ramp.md): the 0 to 1 fade the ranges use between bands.
- [dofmip](dofmip.md): mip bias by distance for focus blur; `sh4der_dofmip_combine` merges its code with this one.
