---
title: "Focus pull by texture blur [dofmip]: depth of field by mip bias"
tags: [effect, focus, dofmip, camera, texture, mip]
updated: 2026-12-06
sources: [include/sh4der_dofmip.h, test/dofmip_test.c, include/sh4der_fakeaf.h, README.md "The dofmip effect"]
---
# Focus pull by texture blur [dofmip]: depth of field by mip bias

**What you will learn:** how to make textures near and far from a focus distance go soft, with no extra pass and no video memory.
**For:** a programmer with a cutscene or close-up camera that keys a focus pull.

## What it is

A camera with a wide lens opening has one distance that is sharp; everything nearer or farther goes soft. The PVR can soften a texture by reading a smaller copy of it (a mip level), and each polygon header can ask for a little more softness than usual (the mip bias). This header works out, for each polygon or object, how much softness its distance from the focus asks for, and gives the bias code its header takes.

**What it looks like:** a close-up face stays crisp while the textured wall behind it goes soft; pull the focus and the softness moves. Textures go soft; flat colours, outlines and silhouettes stay sharp, so on art with little texture the effect is faint.

## How the blur is chosen

- The **sharp zone** is from `focus - range` to `focus + range` metres along the view. Inside it the code is 4 (no bias).
- Outside it the blur grows with the change in 1 / depth from the zone's edge, as a real lens's blur does: a near object blurs fast, a far wall slowly.
- It reaches its side's strength (`near_strength` in front, `far_strength` behind) when that change is `reach` times 1 / focus.
- `curve` shapes the ramp: above 1 the blur holds back and rises late, under 1 most of it comes early.
- The codes run 4 to 15, a quarter level each; 15 is the blurriest, 2.75 levels past none.

## Try this first

1. Once a frame: `sh4der_dofmip_prepare(&d, focus, range, 1.5f, 1.5f, 0.0f, 0.0f)`. Strengths 1.0 to 2.0 are a good start; a `curve` of 0 takes `SH4DER_DOFMIP_CURVE` 1.0 (a straight ramp), a `reach` of 0 takes `SH4DER_DOFMIP_REACH` 1.0.
2. Per polygon: `code = sh4der_dofmip_code(&d, sh4der_dofmip_depth(eye, forward, centre))`.
3. Batch by `sh4der_dofmip_bucket(code)`, one header a bucket, with the code as the header's mip bias.

Header: [include/sh4der_dofmip.h](../../include/sh4der_dofmip.h). Header only, all inline.

## How to add it

1. At load: make sure the textures that should blur have mip maps. Compile one polygon header for each code 4 to 15 you will use (12 buckets; KallistiOS: set `cxt.txr.mipmap_bias` before `pvr_poly_compile`).
2. Once a frame, from the camera's keyed tracks: `sh4der_dofmip_prepare(&d, focus, range, near_strength, far_strength, curve, reach)`, `d` a `sh4der_dofmip_t`.
   - `focus`: metres to the sharp plane, at least `SH4DER_DOFMIP_NEAR_MIN` 0.1.
   - `range`: metres either side that stay sharp, 0 or more.
   - `near_strength`, `far_strength`: levels of blur at full, each held to 0 .. `SH4DER_DOFMIP_LEVELS_MAX` 2.75.
   - `curve`: the ramp's power, held to 0.1 .. 50 (0 or under takes 1.0).
   - `reach`: 0 or under takes 1.0.
   - It returns 0 when a number cannot be used, and then nothing blurs. Nothing is kept between frames: any easing of the focus is yours.
3. Per polygon (the depth of its middle) or per object (its centre): `z = sh4der_dofmip_depth(eye, forward, point)` (`forward` a unit vector), then `code = sh4der_dofmip_code(&d, z)`. Or `sh4der_dofmip_levels(&d, z)` then `sh4der_dofmip_code_of(levels)` when you want the level too.
4. On a floor that also takes [fakeaf](fakeaf.md)'s sharper code: `sh4der_dofmip_combine(faf_code, code)`.
5. Put each polygon in batch `sh4der_dofmip_bucket(code)` and send each batch under its header.

## Settings

| Macro | Value | What it does |
|---|---|---|
| `SH4DER_DOFMIP_CURVE` | 1.0 | The ramp's power when you pass 0 (straight) |
| `SH4DER_DOFMIP_CURVE_MIN` | 0.1 | Least power taken |
| `SH4DER_DOFMIP_CURVE_MAX` | 50.0 | Most power taken |
| `SH4DER_DOFMIP_REACH` | 1.0 | Share of 1 / focus in 1 / depth that takes the blur to full, when you pass 0 |
| `SH4DER_DOFMIP_LEVELS_MAX` | 2.75 | Most blur, levels past none (code 15) |
| `SH4DER_DOFMIP_NEAR_MIN` | 0.1 | Metres: the sharp zone's near end is never closer |
| `SH4DER_DOFMIP_CODE_NONE` | 4 | The code for no bias (fixed) |
| `SH4DER_DOFMIP_CODE_MAX` | 15 | The blurriest code (fixed) |
| `SH4DER_DOFMIP_CODES` | 12 | Codes, and so buckets, it gives (fixed) |

With `range` 0 and `reach` 1, the blur is full at infinity and full at half the focus distance.

## Pitfalls

- A texture with no mip maps cannot blur this way.
- Only textures blur. For a blur that includes edges and flat colours, blur the frame ([focus](focus.md)).
- The most blur is 2.75 levels, about 6 texels at the base level: a soft background, not a wide bokeh.
- Use the depth along the view (`sh4der_dofmip_depth`), not the distance to the eye. A depth at or behind the eye gives no blur.
- Two neighbouring polygons can round to different codes and show a quarter-level step. Give large flat surfaces one code per object.
- A blurrier bias changes what the PVR reads; check your frame time with it on and off.

## See also

- [fakeaf](fakeaf.md): the same bias field used to sharpen a floor.
- [Fake focus blur [focus]](focus.md): a region blur that does include edges.
- [Camera and screen guide](../start-here/genre-camera-and-screen.md)
