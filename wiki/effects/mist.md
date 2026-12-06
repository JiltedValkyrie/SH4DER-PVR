---
title: Mist bank [mist] (a bank of slices)
tags: [effect, mist, fog, translucent]
updated: 2026-12-06
sources: [include/sh4der_mist.h, README.md "The mist effect (a bank of slices)", test/mist_test.c]
---
# Mist bank [mist]: a fog bank with a shape

**What you will learn:** how to draw a fog bank that things can walk into, as a stack of upright see-through sheets, with the calls in the order you make them.
**For:** a programmer adding ground fog in a street, mist on water, steam from a vent, or low cloud round a peak.

> **In plain words.** Mist is a stack of upright see-through sheets, one behind another, each with soft drifting cloud on it. Things can walk into the bank and be lost in it. Each sheet fades out as you get close, so you never walk into a hard flat wall. Table fog only tints what is far away; a mist bank gives the fog a shape, a band with a soft top that sits on the ground. The [glossary](../glossary.md) explains the drawing terms.

## What it looks like

A low band of fog across the scene. Its top is soft, not a ruled line. The cloud in it slides sideways and wobbles slowly, and no two sheets move together, so the bank seethes. A figure that stands in it is partly hidden by the sheets in front and hides the ones behind. As the eye comes close to a sheet, that sheet thins out.

## How it works

The bank is `slices` sheets (12 by default, at most 16) spaced evenly through `depth` world units along a direction in the ground plane. Each sheet is `2 x half_width` wide and stands from `base_y` up to `top_y`. Its lowest part has the full alpha; over the top `feather` units the alpha falls to 0. Each sheet's texture slides and wobbles at its own speed and phase, all hashed from the sheet's number and `seed`. Nothing is stored between frames: every call works everything out from the block you pass.

## How to add it

1. **Make the noise once, at load.** `sh4der_mist_noise(noise, 64, 64, seed)` fills a `uint8_t` array with soft cloud, one byte a texel (0 clear, 255 thick). It returns 1, or 0 for a bad argument (nothing is written). Pack those bytes as the alpha of your 64 x 64 texture, with the fog colour in the other bits, and load it into video memory with your own texture code.

   ```c
   static uint8_t noise[64 * 64];
   sh4der_mist_noise(noise, 64, 64, 1u);
   ```

2. **Set up the bank.** `sh4der_mist_t bank; sh4der_mist_init(&bank);` gives the defaults (a 6 m wide bank, 0 to 3 m high, 12 m deep, along +z). Then change the fields you need: `x`, `z` (the centre of the near face), `dir_x`, `dir_z` (the direction the sheets are stacked along, in the ground plane), `half_width`, `base_y`, `top_y`, `feather`, `depth`, `opacity`, `near_fade`, `tile`, `slices`, `seed`.
3. **Check the block.** `if (!sh4der_mist_valid(&bank)) { /* fix it */ }`. It checks that every field is finite and in range (the limits are listed under Settings). `sh4der_mist_slice` returns nothing for an invalid block, so check it once after you edit.
4. **Each frame, for each sheet.** For `i` from 0 to `bank.slices - 1`:

   ```c
   sh4der_mist_vtx_t v[SH4DER_MIST_SLICE_VERTS];
   unsigned n = sh4der_mist_slice(&bank, i, time_s, eye, v);
   ```

   `time_s` is the time in seconds, `eye` the camera's position `float[3]`. The call returns 6 (`SH4DER_MIST_SLICE_VERTS`) when the sheet is to be drawn, and 0 when there is nothing to draw. Nothing is written on 0. Zero comes back for a sheet the eye is level with or behind, one that has faded to nothing, or a bad input.
5. **Project and check.** Project each `v[k]` (x, y, z) with your own camera, and take `v[k].u`, `v[k].v` as the texture coordinate and `v[k].alpha` as the vertex alpha. Test each triangle with `sh4der_tri_area_ok(a, b, c, near_z, SH4DER_GUARD_MIN_AREA2)` before you send it.
6. **Submit.** The six vertices are one strip of four triangles: (0, 1, 2), (1, 2, 3), (2, 3, 4), (3, 4, 5). Send them in the translucent list with your compiled header: your noise texture, blend source alpha / inverse source alpha, depth test on, depth write off, no culling. The vertex colour is the fog colour, and the vertex alpha is `v[k].alpha`.

The module does not sort the sheets. The PVR's translucent sort puts them in order with the rest of the scene.

## Variants

- **A thinner or thicker bank:** change `slices` (1 to 16). Fewer sheets cost less fill and look less dense.
- **A moving bank:** change `half_width`, `top_y`, `depth` or `opacity` over time in your own code. Each call recomputes from the block, so the bank grows, shrinks or thins without any state.
- **Other places the same bank fits:** steam over a vent, dust in a valley, low cloud round a peak.

## Settings

| Macro | Value | What it does |
|---|---|---|
| `SH4DER_MIST_SLICES` | 12 | Sheets in a bank by default |
| `SH4DER_MIST_MAX_SLICES` | 16 | Most sheets a bank may have |
| `SH4DER_MIST_OPACITY` | 0.7 | Share of the light the whole bank stops, looking through all of it (0 to 1) |
| `SH4DER_MIST_FEATHER` | 2.0 | Height of the soft top, world units (metres) |
| `SH4DER_MIST_NEAR_FADE` | 3.0 | Distance at which a sheet starts to fade as the eye nears it |
| `SH4DER_MIST_DRIFT` | 0.02 | Sideways slide of the texture, texture widths a second |
| `SH4DER_MIST_SEETHE` | 0.03 | Up-and-down wobble of the texture, texture heights |
| `SH4DER_MIST_SEETHE_RATE` | 0.4 | Wobble speed, radians a second |
| `SH4DER_MIST_TILE` | 8.0 | World units one texture width covers across a sheet |

The block that `sh4der_mist_init` fills:

| Field | Default | What it is |
|---|---|---|
| `x`, `z` | 0, 0 | Centre of the near face |
| `dir_x`, `dir_z` | 0, 1 | Direction the sheets are stacked along (stacked along +z) |
| `half_width` | 3 | Half the width across that direction |
| `base_y`, `top_y` | 0, 3 | Bottom and top of the bank |
| `feather` | 2.0 | As `SH4DER_MIST_FEATHER` |
| `depth` | 12 | Distance from the first sheet to the last |
| `opacity` | 0.7 | As `SH4DER_MIST_OPACITY` |
| `near_fade` | 3.0 | As `SH4DER_MIST_NEAR_FADE` |
| `drift`, `seethe`, `seethe_rate`, `tile` | as above | As the macros of the same names |
| `slices` | 12 | As `SH4DER_MIST_SLICES` |
| `seed` | 1 | Any number: another seed, another movement |

Limits that `sh4der_mist_valid` checks: `top_y` above `base_y`; `half_width` above 0; `depth` 0 or more; `opacity` 0 to 1; `tile` from 0.01 up; `slices` 1 to 16; the direction's squared length between 0.81 and 1.21 (a direction within 10 % of unit length).

## Pitfalls

- **A sheet the eye is level with or past is not drawn.** `sh4der_mist_slice` returns 0 for it. It measures along the bank's own direction, not the camera's view.
- **A sheet that reaches behind the near plane is not cut.** A wide sheet close to the camera comes back whole. Your own clipper or the area guard must deal with the part behind the near plane.
- **Check the block after editing it.** An invalid block makes every sheet come back 0, with no message. Call `sh4der_mist_valid` after a change.
- **Time must stay small.** A time so large that the texture position overflows makes the call return 0. Wrap the time in your own code.
- **Noise once, at load.** `sh4der_mist_noise` is a setup call. Do not call it per frame.
- **Fill is the cost.** Every sheet covers its whole area on screen, so a bank that fills the view is many full-screen blended layers. Keep the bank low and partial (a band across the scene, not a wall across the view), or use fewer sheets.
- **Depth write off, blend on.** A depth write would hide things behind a sheet that should show through it.

## Related

- [Drifting specks [motes]](motes.md): small dust and embers for the same air.
- [Names](names.md): every effect's name and which genre it sits in.
- [Genre: water and weather](../start-here/genre-water-and-weather.md): where a mist bank fits among the water and weather effects.
- [Budgets](../limits/budgets.md) and [recommended limits](../limits/recommended-limits.md): how many layers a frame can pay for.
- [Glossary](../glossary.md): the drawing terms used here.
