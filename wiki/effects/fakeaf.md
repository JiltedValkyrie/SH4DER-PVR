---
title: "Sharper far floors [fakeaf]: fake anisotropic filtering"
tags: [effect, filter, texture, mip, bias, floor]
updated: 2026-12-06
sources: [include/sh4der_fakeaf.h, test/fakeaf_test.c, demo/psm/fakeaf.h, README.md "The fakeaf effect"]
---
# Sharper far floors [fakeaf]: fake anisotropic filtering

![A torch-lit stone corridor whose far floor and walls stay sharp](../images/fakeaf.png)

**What you will learn:** why a long floor goes blurry in the distance, and two ways to keep it sharp: a cheap one and a costlier one.
**For:** a programmer with a floor, road or corridor that smears when seen at a low angle.

## Why a far floor goes blurry

A mip-mapped texture is stored at several sizes: full size, half, quarter and so on. Each size is a mip level. For each pixel, the Dreamcast's graphics chip (the PVR, see the [glossary](../glossary.md)) picks one level, based on how much the texture is squeezed on screen.

When you look along a floor, the texture is squeezed a lot in the direction you are looking and hardly at all from side to side. The PVR picks the level for the bigger squeeze, which is the smaller and blurrier copy. So the floor comes out too soft from side to side. Many graphics chips fix this in hardware with anisotropic filtering; the PVR has none, so this library fakes it.

**What to look for:** a far floor whose tile lines and cracks stay readable instead of smearing. Judge it by eye on your own floor, with the effect on and off.

## The two ways

Both ways use the **mip bias**: a setting in the polygon header (the block of drawing settings sent in front of each polygon) that tells the PVR to pick a sharper or softer level than it normally would.

| Way | What it does | What it costs |
|---|---|---|
| **Bias by angle** (start here) | Gives each floor polygon a mip bias from how steeply you see it. A polygon facing you keeps its normal level; one seen edge-on gets a sharper level. | One number per polygon, and the polygons grouped by that number. No extra drawing pass. |
| **Distance bands** | Cuts the floor into bands by distance. The nearest band uses the normal texture. Each band after it uses a copy of the texture squashed in the direction of view, so it stays sharp from side to side while still being smoothed along the view. Neighbouring bands fade into each other. | Texture copies in video memory, a floor mesh cut at the band edges, and a second, blended draw inside each fade zone. |

## Try this first

1. For each floor polygon, work out `ndv`: the absolute value of the dot product of the polygon's normal and the direction to the eye. It is 1 when the polygon faces you and 0 when you see it edge-on.
2. Call `code = faf_bias_code(ndv, 1.0f, 1)`.
3. Sort the polygons by code. Compile one polygon header for each code, with that code as the header's mip bias, and draw each group under its header.

`FAF_BIAS_NONE` (4) means a bias of 1.00, which is no change. A code under 4 is sharper.

Header: [include/sh4der_fakeaf.h](../../include/sh4der_fakeaf.h).

## How to add it

### Bias by angle

1. At load, compile up to four headers, one for each code from `least` up to `FAF_BIAS_NONE`. In KallistiOS, write `cxt.txr.mipmap_bias = (pvr_mip_bias_t)code;` before `pvr_poly_compile`; the code is KallistiOS's bias value unchanged.
2. Every frame, for each floor polygon, call `faf_bias_code(ndv, strength, least)`.
   - `strength` (0 to 1) is how much sharper a polygon seen edge-on gets. 1 is the full amount.
   - `least` (1 to 4) is the sharpest code allowed. Too sharp, and the floor shimmers in the direction of view.
3. Draw the polygons group by group, each under its header.

The bias is `1 - strength x (1 - sqrt(ndv))`, rounded to quarters; the code is the bias times 4. The square root is a choice, not a rule of nature, so tune `strength` by eye.

### Distance bands (only if the bias is not enough)

1. At load, make the table of bands: `faf_table_default(t)`, or `faf_table_from(t, n, focal, eye_h, texels_m, share)` from your own floor's numbers (the focal length in pixels, the eye's height, the texels per metre, and `share`, from 0 to 1: where between one band's start and the next its fade zone begins). Check the table with `faf_table_ok(t, n)`.
2. At load, make the squashed texture copies. Each copy has a shift: shift 1 halves the texture's rows once, shift 2 halves them twice, shift 3 three times. Call `faf_stretch_bytes(w, h, shifts)` once, with the highest shift, to learn how much video memory all the copies need. Then, for each band after the first, `faf_stretch(src, w, h, shift, dst)` makes its copy. The source must be RGB565 with its rows in plain order, not twiddled (the PVR's interleaved texture layout, see the [glossary](../glossary.md)). Upload each copy as its own texture.
3. Every frame, cut each long floor quad at the fade zones. Call `faf_edges(t, n, edge)` once, then `faf_cuts(edge, ne, d0, d1, s)` for each quad.
4. For each piece, `faf_piece(t, n, dist, &opaque, &blend)` tells you which copy draws it solid, and which copy (if any) is blended over it. The blended copy's vertex alpha is `faf_alpha(&t[opaque], dist)`, where `opaque` is the band drawn solid.

## Settings

The default table (`faf_table_default`) suits an eye about 1.6 m above the floor. These are starting values to tune by eye:

| Band | Starts at (m) | Fade length (m) | Bias code | Texture copy (shift) |
|---|---|---|---|---|
| 0 | 0 | 0 | 4 | 0 (the normal texture) |
| 1 | 6 | 2 | 3 | 1 |
| 2 | 14 | 4 | 2 | 2 |
| 3 | 30 | 8 | 2 | 3 |

Fixed in the header: `FAF_RANGES_MAX` 4, `FAF_BIAS_NONE` 4.

## Pitfalls

- **Start with the bias by angle.** It adds no drawing pass, only grouping. The distance bands cost video memory and a cut mesh.
- **Leave polygons that face you alone.** Only polygons seen at a low angle need a sharper bias; walls facing you keep code 4.
- **Keep each band to about a doubling of distance.** A squashed copy has no mip levels of its own (PVR mip maps must be square), so a band that covers too much distance is sampled too coarsely: the texture is shrunk on screen more than its one level allows.
- **Use `faf_table_from` for your own floor; the default table is only a first guess.** The squeeze grows with the square of the distance, so `faf_table_from` puts the band edges about 1.4 times apart (where the floor has 2, 4 and 8 texels per pixel in the direction of view).
- **A sharper bias makes the PVR work harder.** Check your frame time with it on and off.

## See also

- [ramp](ramp.md): the 0 to 1 fade the bands use between each other.
- [dofmip](dofmip.md): mip bias by distance for focus blur; `sh4der_dofmip_combine` merges its code with this one.
