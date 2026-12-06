---
title: "Shadow fade by distance [distfade]: a ground layer that thins out and stops past a reach"
tags: [effect, distfade, shadow, routine]
updated: 2026-12-06
sources: [include/sh4der_distfade.h, include/sh4der_ramp.h, test/distfade_test.c, README.md "The distfade effect", AGENTS.md "Files"]
---
# Shadow fade by distance [distfade]: a ground layer that thins out and stops past a reach

**What you will learn:** how to fade a layer laid over the ground (a shadow, a light map, a dirt layer) out with distance from the camera, and how to leave out the far ground squares completely.
**For:** a programmer whose ground shadow layer costs the graphics chip too much fill far away.

> **In plain words.** Far from the camera a shadow is a few pixels, but the graphics chip (the PVR) still pays for every pixel of ground the shadow layer covers. This fades the layer out over the last few metres before a distance you pick, and skips the far ground squares completely. The shadow near you looks the same; far away it is gone.

## What it looks like

Out to the reach less the feather, the layer is whole. Over the feather (5 m by default) it thins out in a straight ramp. At the reach and beyond there is none. The distance is along the ground (x and z); height does not count.

## Try this first

1. Feather: `SH4DER_DISTFADE_FEATHER` 5 m.
2. Reach: the library has no reach default. The shadow demo's playable town (the `PSM_PLAYABLE` build) uses 20 m (`PSM_FADE_REACH_DEFAULT` in `demo/psm/psm_dc.c`); its other builds use 0, which is off. Pick the reach for your own place.
3. Make the layer's texture RGB565, and draw it through the fade header only while the fade is on.

Header: [include/sh4der_distfade.h](../../include/sh4der_distfade.h).

## How it works

A point keeps all of the layer inside `reach - feather`, none of it at `reach` and beyond, and a straight share between. A ground cell is drawn only when one of its four corners keeps some of the layer. The PVR blends the corners' colours across a triangle, so a cell whose corners all keep nothing would draw nothing: leaving it out changes no pixel.

A shadow layer multiplies the screen by the shadow's picture. A multiply cannot be faded by the vertex colour, because a colour can only darken. So the fade uses a second form of the layer: the vertex's alpha mixes the multiplied screen with the plain screen. At full alpha it is the old layer; at zero it is the plain screen.

Header only; the ramp is [sh4der_ramp.h](../../include/sh4der_ramp.h).

## How to add it

1. At load, beside the layer's own polygon header: copy the layer's `pvr_poly_cxt_t`, call `sh4der_distfade_cxt(&copy)` on the copy (Dreamcast), and compile it with `pvr_poly_compile`. This is the fade form of the layer. Keep both headers.
2. Once a frame, at the eye: `sh4der_distfade_make(&f, eye, reach, SH4DER_DISTFADE_FEATHER)` with `f` a `sh4der_distfade_t`. It returns 1 when the fade is on. A reach that is not above 0 turns the fade off, and then every point keeps the whole layer.
3. Give each ground vertex its byte: `sh4der_distfade_bytes(&f, positions, stride, n, bytes, out_stride)` over the world positions (`stride` and `out_stride` in bytes; use 1 for a plain byte array). It returns how many points keep some of the layer. For one point, `sh4der_distfade_byte(&f, p)` gives 255 to 0 and `sh4der_distfade_k(&f, p)` gives 1 to 0.
4. When you send the ground cells, send a cell only if `sh4der_distfade_quad(b0, b1, b2, b3)` is 1 (for a single triangle, `sh4der_distfade_tri`). Do this test only when the fade is on (`sh4der_distfade_on(&f)`).
5. Colour each vertex of a sent cell with `sh4der_distfade_argb_at(&f, byte)`. It is white when the fade is off (the plain multiply layer) and `sh4der_distfade_argb(byte)` when on.
6. Draw the layer with the fade header from step 1 when `sh4der_distfade_on(&f)`, and the plain header when not.

## Settings

| Macro | Value | What it does |
|---|---|---|
| `SH4DER_DISTFADE_FEATHER` | 5.0 | Metres from whole to nothing, ending at the reach |

The reach is your own choice per scene. A closed place whose farthest ground point is nearer than the reach leaves nothing out, so the reach must be shorter than the farthest ground you draw for the fade to save anything. The feather is 0 or more: 0 gives a hard step at the reach, and a feather longer than the reach fades the whole reach.

## Pitfalls

- Keep the feather wider than the ground's cells near the reach, or the fade follows the cells and not a circle: the PVR blends between vertices.
- Use it only on a shadow with no self-shadow (the PVR-drawn map of [psm_a](psm-route-a.md)). A shadow that shades the casters themselves would lose that far away too.
- The fade header reads the vertex's alpha, not the texture's. A layer whose texture has its own alpha is not faded correctly. The layer's texture should be RGB565.
- Compile the fade header at load, not in the frame, and keep the plain header for when the fade is off.
- Call `sh4der_distfade_make` once a frame, not once per vertex.

## See also

- [Distance ramp [ramp]](ramp.md) (the ramp it uses), [Moving shadows drawn by the PVR [psm_a]](psm-route-a.md), [Sun shadow map [psm]](psm.md), [Cost sweep [costsweep]](costsweep.md), [Test camera walk [campath]](campath.md)
