---
title: "Shadow fade by distance [distfade]: a ground layer that thins out and stops past a set distance"
tags: [effect, distfade, shadow, routine]
updated: 2026-12-06
sources: [include/sh4der_distfade.h, include/sh4der_ramp.h, test/distfade_test.c, README.md "The distfade effect", AGENTS.md "Files"]
---
# Shadow fade by distance [distfade]: a ground layer that thins out and stops past a set distance

**What you will learn:** how to fade out a layer drawn over the ground (a shadow, a light map, a dirt layer) as it gets further from the camera, and how to skip the far squares of ground completely.
**For:** a programmer whose ground shadow layer costs the graphics chip too much drawing time far away.

## What it is

Far from the camera, a shadow on the ground covers only a few pixels, but the graphics chip (the PVR, see the [glossary](../glossary.md)) still has to draw every pixel of ground the shadow layer covers. This helper (`include/sh4der_distfade.h`) fades the layer out over the last few metres before a distance you pick, called the reach, and then skips the far squares of ground completely. The shadow near you looks the same; far away it is gone.

## What it looks like

Up to the reach minus a fade width (the feather), the layer is drawn in full. Over the feather, 5 m by default, it thins out evenly. At the reach and beyond there is none of it. The distance is measured along the ground, in x and z; height does not count.

## Try this first

1. Feather: `SH4DER_DISTFADE_FEATHER`, 5 m.
2. Reach: the library has no default reach. The shadow demo (the demo program in `demo/psm`, a small town with moving shadows) has a playable town (the `PSM_PLAYABLE` build) that uses 20 m (`PSM_FADE_REACH_DEFAULT` in `demo/psm/psm_dc.c`); its other builds use 0, which turns the fade off. Pick the reach that suits your own scene.
3. Give the layer's texture the RGB565 format (16-bit colour with no alpha), and draw it with the fade's polygon header only while the fade is on. A polygon header is the block of drawing settings the PVR reads before a group of triangles.

Header: [include/sh4der_distfade.h](../../include/sh4der_distfade.h).

## How it works

A point on the ground keeps all of the layer when it is nearer than `reach - feather`, none of it at `reach` and beyond, and an even share in between.

The ground is drawn as square cells. A cell is drawn only when at least one of its four corners keeps some of the layer. The PVR blends the corners' colours across each triangle, so a cell whose corners all keep nothing would draw nothing anyway. Leaving it out changes no pixel and saves the drawing time.

A shadow layer works by multiplying the picture on screen by the shadow's picture. A multiply cannot be faded out with the vertex colour, because a colour can only make things darker. So the fade uses a second version of the layer, in which each vertex's alpha (its see-through value) mixes the multiplied picture with the untouched picture. At full alpha this is the normal shadow layer; at zero alpha it is the untouched picture.

It is all in the header; the even ramp comes from [sh4der_ramp.h](../../include/sh4der_ramp.h).

## How to add it

1. At load, next to the layer's own polygon header: copy the layer's `pvr_poly_cxt_t` (KallistiOS's description of the drawing settings), call `sh4der_distfade_cxt(&copy)` on the copy (Dreamcast only), and compile it with `pvr_poly_compile`. This is the fading version of the layer. Keep both headers.
2. Once per frame, at the camera's position: call `sh4der_distfade_make(&f, eye, reach, SH4DER_DISTFADE_FEATHER)`, where `f` is a `sh4der_distfade_t`. It returns 1 when the fade is on. A reach that is not above 0 turns the fade off, and then every point keeps the whole layer.
3. Give each ground vertex its byte: call `sh4der_distfade_bytes(&f, positions, stride, n, bytes, out_stride)` over the world positions. `stride` and `out_stride` are in bytes; use an `out_stride` of 1 for a plain byte array. It returns how many points keep some of the layer. For a single point, `sh4der_distfade_byte(&f, p)` gives a value from 255 down to 0, and `sh4der_distfade_k(&f, p)` gives the same share from 1 down to 0.
4. When you send the ground cells, send a cell only if `sh4der_distfade_quad(b0, b1, b2, b3)` returns 1 for its four corner bytes (for a single triangle, use `sh4der_distfade_tri`). Make this test only while the fade is on (`sh4der_distfade_on(&f)`).
5. Colour each vertex of a cell you send with `sh4der_distfade_argb_at(&f, byte)`. When the fade is off this is white, which gives the normal multiply layer; when it is on, it is `sh4der_distfade_argb(byte)`.
6. Draw the layer with the fading header from step 1 when `sh4der_distfade_on(&f)` is true, and with the normal header when it is not.

## Settings

| Macro | Value | What it does |
|---|---|---|
| `SH4DER_DISTFADE_FEATHER` | 5.0 | How many metres the layer takes to fade from full to nothing, ending at the reach |

You choose the reach for each scene. In a closed space whose farthest ground point is nearer than the reach, nothing is left out, so the reach must be shorter than the farthest ground you draw for the fade to save any time. The feather can be 0 or more: 0 gives a hard edge at the reach, and a feather longer than the reach fades the layer all the way from the camera.

## Pitfalls

- Keep the feather wider than the ground cells near the reach. Otherwise the fade follows the edges of the cells instead of a circle, because the PVR only blends between vertices.
- Use it only on a shadow that does not fall on the objects casting it (such as the map the graphics chip draws in [Moving shadows drawn by the PVR [psm_a]](psm-route-a.md)). A shadow that also shades the casters themselves would lose that shading far away too.
- The fading header reads the vertex's alpha, not the texture's. A layer whose texture has its own alpha does not fade correctly, so the layer's texture should be RGB565.
- Compile the fading header at load, not during the frame, and keep the normal header for when the fade is off.
- Call `sh4der_distfade_make` once per frame, not once per vertex.

## See also

- [Distance ramp [ramp]](ramp.md) (the ramp it uses), [Moving shadows drawn by the PVR [psm_a]](psm-route-a.md), [Sun shadow map [psm]](psm.md), [Cost sweep [costsweep]](costsweep.md), [Test camera walk [campath]](campath.md)
