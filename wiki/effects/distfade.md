---
title: "Shadow fade by distance [distfade]: a ground layer that thins out and stops past a reach"
tags: [effect, distfade, shadow, routine, prototype]
updated: 2026-11-28
sources: [include/sh4der_distfade.h, test/distfade_test.c, README.md "The distfade effect", README.md "The shadow demo's shadow fade test (route A)", demo/psm/psm_fade_sweep.h, demo/psm/test/psm_fade_test.c, AGENTS.md "Files"]
---
# Shadow fade by distance [distfade]: a ground layer that thins out and stops past a reach

**What you will learn:** how a shadow laid over the ground can fade out with distance from the camera, why the cells past the fade can be left out with no change to the picture, and what is and is not proven.
**For:** a programmer whose ground shadow (or light map, or dirt layer) costs the graphics chip too much fill far away.

> **In plain words.** Far from the camera a shadow is a few pixels, but the graphics chip (the PVR) still pays for every pixel of ground the shadow layer covers. This fades the layer out over the last few metres before a distance you pick, and skips the far ground squares completely. The shadow near you looks the same; far away it is gone.

## Try this first

1. The feather: `SH4DER_DISTFADE_FEATHER` 5.0 m (include/sh4der_distfade.h; the owner's: whole to the reach less 5 m, nothing at the reach). ADVISED.
2. The reach: no measured value yet. The shadow fade test measured 8 to 30 m on the closed square, one console, one run, 2026-11-30 (PVR-212 to PVR-215): the layer's PVR time FULL 7.5 ms, D8 6.3, D15 7.2 on the line move; frame time did not fall (the frame is CPU-bound); the worst frame is within 10 ms from D8 to D15. D30 and above equal FULL, so the 40 m default leaves nothing out in the closed square. The ledger's advised 40 to 50 m is chosen, not measured ([frame budget](../limits/frame-budget.md)). ADVISED.
3. Once a frame: `sh4der_distfade_make(&f, eye, reach, SH4DER_DISTFADE_FEATHER)`, then `sh4der_distfade_bytes` over the ground's vertices. ADVISED.
4. Send a ground cell only when `sh4der_distfade_quad` says 1, with the vertex colour `sh4der_distfade_argb_at(&f, byte)`, and draw it with a header made by `sh4der_distfade_cxt`. NOT RUN on a console.

On a console: no figures.

Header: [include/sh4der_distfade.h](../../include/sh4der_distfade.h). Call order: [Call order](#call-order).

## What it does

A point keeps all of the layer out to the reach less the feather, none of it at the reach and past it, and a straight share between. The distance is along the ground (x and z): the height does not count. A ground cell is drawn only when one of its corners keeps some of the layer. The graphics chip blends the corners' colours across a triangle, so a cell whose corners all keep nothing would draw nothing: skipping it changes no pixel.

A shadow layer multiplies the screen by the shadow's picture. A multiply cannot be faded by the vertex colour, because a colour can only darken. So the fade uses a second form of the layer: the vertex's alpha mixes the multiplied screen with the plain screen. At full alpha it is the old layer; at zero it is the plain screen.

Header only. CPU only, plus one more polygon header.

Version: PROTOTYPE v0.1, host tested (`test/distfade_test.c`).

## Call order

1. At load, beside the layer's header: copy its context, `sh4der_distfade_cxt(&copy)`, compile it.
2. Each frame, after the ground's map coordinates: `sh4der_distfade_make(&f, eye, reach, SH4DER_DISTFADE_FEATHER)`; if it returns 1, `sh4der_distfade_bytes(&f, positions, stride, n, bytes, 1)`.
3. In the cell test: with the fade on, a cell is sent only when `sh4der_distfade_quad` of its four corners' bytes is 1.
4. In the send: the vertex colour `sh4der_distfade_argb_at(&f, byte)` (white with the fade off); the faded header when `sh4der_distfade_on(&f)`.

## Cost

| Item | Cost | Status |
|---|---|---|
| CPU a vertex | a few multiplies and two compares; a square root only in the feather | ESTIMATE (not measured) |
| CPU a frame | one reciprocal (`sh4der_distfade_make`) | ESTIMATE |
| RAM | 24 B of fade, one byte a ground vertex (the caller's) | as-stated |
| VRAM | 0 | |
| Layer vertices, shadow demo, closed square | FULL 2,669 to 3,511 a frame (mean over a move); D10 1,693 to 2,144; D20 2,463 to 3,296 | DERIVED (host count, `demo/psm/test/psm_fade_test.c`) |

PVR time rows: PVR-212 to PVR-214 (MEASURED, one console, one run). Open: the TA error events read 1,460 in every row, OFF included (PVR-215), so no row is yet shown free of lost vertices.

## Recommended limits

- Keep the feather wider than the ground's cells near the reach, or the fade follows the cells and not a circle.
- Use it only on a shadow with no self-shadow (route A). A shadow that shades the casters themselves would lose that far away too.
- Status ADVISED. The sweep ran once: it saves at most 1.2 ms of PVR time and no frame time. To prove a reach: a second console and run, a clear photo of page 2's CRC, and PVR-215 explained.

## Tuning

| Macro | Default | Meaning | Status |
|---|---|---|---|
| `SH4DER_DISTFADE_FEATHER` | 5.0 | Metres from whole to nothing, ending at the reach | ADVISED (the owner's) |

## Pitfalls

- The fade's header reads the vertex's alpha, not the texture's: a layer whose texture has its own alpha is not faded right.
- The form relies on an RGB565 texture's alpha reading as 1 (DERIVED, NOT RUN).
- On the closed square no ground point is farther than 31.6 m from the walk (host count): a reach of 35 m or more leaves nothing out.

## Open

- The PVR's time with the fade at each reach, and the frame time (the shadow fade test, NOT RUN).
- Whether the fade's header costs more than the plain layer's (D75 against FULL in the same test).

## Related

- [Distance ramp [ramp]](ramp.md) (the ramp it uses), [Moving shadows drawn by the PVR [psm_a]](psm-route-a.md), [Sun shadow map [psm]](psm.md), [Cost sweep [costsweep]](costsweep.md), [Test camera walk [campath]](campath.md)
