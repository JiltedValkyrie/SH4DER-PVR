---
title: "Focus pull by texture blur [dofmip]: depth of field by mip bias"
tags: [effect, focus, dofmip, camera, texture, mip]
updated: 2026-12-06
sources: [include/sh4der_dofmip.h, test/dofmip_test.c, include/sh4der_fakeaf.h, README.md "The dofmip effect"]
---
# Focus pull by texture blur [dofmip]: depth of field by mip bias

**What you will learn:** how to make textures nearer and farther than a chosen focus distance go soft, with no extra drawing pass and no extra video memory.
**For:** a programmer with a cutscene or close-up camera who wants to animate the focus.

## What it is

A real camera with a wide lens opening keeps one distance sharp; everything nearer or farther goes soft. This page fakes that on the Dreamcast's graphics chip (the PVR, see the [glossary](../glossary.md)).

Two things make it work:

- **Mip maps.** A mip-mapped texture is stored at several sizes: full size, half, quarter and so on. Each smaller size is called a mip level. When the PVR reads a smaller level, the texture looks softer.
- **Mip bias.** Every polygon is sent with a small block of drawing settings in front of it, the polygon header. One of those settings, the mip bias, tells the PVR to pick a smaller (softer) or larger (sharper) level than it normally would.

This library works out, for each polygon or object, how much softness its distance from the focus asks for, and gives you the bias code to put in its polygon header.

**What it looks like:** in a close-up, the face stays crisp while the textured wall behind it goes soft. Move the focus and the softness moves with it. Only textures go soft: flat colours, outlines and silhouettes stay sharp, so on art with little texture the effect is faint.

## How the amount of blur is chosen

- The **sharp zone** runs from `focus - range` to `focus + range` metres along the view. Inside it the code is 4, which means no bias.
- Outside the zone, the blur grows with how much 1 / depth has changed since the zone's edge. A real lens behaves the same way: something in front of the focus blurs quickly as it comes nearer, and a far wall blurs slowly.
- The blur reaches its full strength for that side (`near_strength` in front, `far_strength` behind) when that change equals `reach` times 1 / focus.
- `curve` shapes the ramp. Above 1, the blur holds back and rises late; under 1, most of it comes early.
- The codes run from 4 to 15, each a quarter of a mip level more blur. Code 15 is the blurriest, 2.75 levels softer than none.

## Try this first

1. Every frame, call `sh4der_dofmip_prepare(&d, focus, range, 1.5f, 1.5f, 0.0f, 0.0f)`. Strengths of 1.0 to 2.0 are a good start. A `curve` of 0 takes `SH4DER_DOFMIP_CURVE` 1.0 (a straight ramp), and a `reach` of 0 takes `SH4DER_DOFMIP_REACH` 1.0.
2. For each polygon, call `code = sh4der_dofmip_code(&d, sh4der_dofmip_depth(eye, forward, centre))`.
3. Group the polygons by `sh4der_dofmip_bucket(code)`. Send each group under its own polygon header, with the code as that header's mip bias.

The code is all in one header file, [include/sh4der_dofmip.h](../../include/sh4der_dofmip.h), with no `.c` file to build.

## How to add it

1. At load, make sure the textures you want to blur have mip maps. Compile one polygon header for each code from 4 to 15 that you will use (up to 12 groups). In KallistiOS, set `cxt.txr.mipmap_bias` before `pvr_poly_compile`.
2. Every frame, take the focus values from your camera's animation and call `sh4der_dofmip_prepare(&d, focus, range, near_strength, far_strength, curve, reach)`, where `d` is a `sh4der_dofmip_t`.
   - `focus`: the distance in metres to the sharp plane, at least `SH4DER_DOFMIP_NEAR_MIN` 0.1.
   - `range`: how many metres either side of the focus stay sharp, 0 or more.
   - `near_strength`, `far_strength`: how many mip levels of blur at full strength, each limited to 0 .. `SH4DER_DOFMIP_LEVELS_MAX` 2.75.
   - `curve`: the ramp's power, limited to 0.1 .. 50 (0 or less takes 1.0).
   - `reach`: 0 or less takes 1.0.
   - It returns 0 when a value cannot be used, and then nothing blurs. It keeps nothing from one frame to the next, so if you want the focus to ease smoothly, ease it yourself.
3. For a polygon, use the depth of its middle; for a whole object, use its centre. Call `z = sh4der_dofmip_depth(eye, forward, point)` (`forward` is a unit vector), then `code = sh4der_dofmip_code(&d, z)`. If you also want the blur in levels, call `sh4der_dofmip_levels(&d, z)` and then `sh4der_dofmip_code_of(levels)`.
4. On a floor that also uses the sharpening code from [fakeaf](fakeaf.md), merge the two with `sh4der_dofmip_combine(faf_code, code)`.
5. Put each polygon in group `sh4der_dofmip_bucket(code)`, and send each group under its header.

## Settings

| Macro | Value | What it does |
|---|---|---|
| `SH4DER_DOFMIP_CURVE` | 1.0 | The ramp's power when you pass 0 (a straight ramp) |
| `SH4DER_DOFMIP_CURVE_MIN` | 0.1 | The smallest power accepted |
| `SH4DER_DOFMIP_CURVE_MAX` | 50.0 | The largest power accepted |
| `SH4DER_DOFMIP_REACH` | 1.0 | When you pass 0: the change in 1 / depth, as a share of 1 / focus, that brings the blur to full |
| `SH4DER_DOFMIP_LEVELS_MAX` | 2.75 | The most blur, in mip levels (code 15) |
| `SH4DER_DOFMIP_NEAR_MIN` | 0.1 | Metres: the near end of the sharp zone is never closer than this |
| `SH4DER_DOFMIP_CODE_NONE` | 4 | The code for no bias (fixed) |
| `SH4DER_DOFMIP_CODE_MAX` | 15 | The blurriest code (fixed) |
| `SH4DER_DOFMIP_CODES` | 12 | How many codes, and so groups, it can give (fixed) |

With `range` 0 and `reach` 1, the blur is full at half the focus distance and at infinity.

## Pitfalls

- A texture with no mip maps cannot blur this way.
- Only textures blur. For a blur that also softens edges and flat colours, blur the whole frame instead ([focus](focus.md)).
- The most blur is 2.75 levels, about 6 texels (texture pixels) at full size. That gives a soft background, not a wide, dreamy lens blur.
- Use the depth along the view (`sh4der_dofmip_depth`), not the straight distance to the eye. A depth at or behind the eye gives no blur.
- Two neighbouring polygons can round to different codes and show a visible step of a quarter level. Give a large flat surface one code for the whole object.
- A blurrier bias changes how much texture the PVR reads. Check your frame time with the effect on and off.

## See also

- [fakeaf](fakeaf.md): the same mip bias setting, used to sharpen a floor.
- [Fake focus blur [focus]](focus.md): a blur of a screen region that softens edges too.
- [Camera and screen guide](../start-here/genre-camera-and-screen.md)
