---
title: Mist bank [mist] (a bank of slices)
tags: [effect, mist, fog, translucent]
updated: 2026-12-06
sources: [include/sh4der_mist.h, README.md "The mist effect (a bank of slices)", test/mist_test.c]
---
# Mist bank [mist]: a fog bank with a shape

![a bank of mist over the snow](../images/mist.png)

**What you will learn:** how to draw a fog bank that things can walk into. The bank is a stack of upright see-through sheets. You will see the calls in the order you make them.
**For:** a programmer adding ground fog in a street, mist on water, steam from a vent, or low cloud round a peak.

> **In plain words.** Mist is a stack of upright see-through sheets, one behind another. Each sheet has soft, drifting cloud on it. Things can walk into the bank and be lost in it. Each sheet fades out as you get close, so you never walk into a hard flat wall. Ordinary distance fog only tints what is far away. A mist bank gives the fog a shape: a band with a soft top that sits on the ground. The [glossary](../glossary.md) explains the drawing terms.

## What it looks like

A low band of fog across the scene. Its top is soft, not a ruled line. The cloud in it slides sideways and wobbles slowly. No two sheets move together, so the bank seethes. A figure that stands in the bank is partly hidden by the sheets in front of it, and it hides the sheets behind. As the eye comes close to a sheet, that sheet thins out.

## How it works

The bank is `slices` sheets (12 by default, at most 16), spaced evenly through `depth` world units along a direction in the ground plane. Each sheet is `2 x half_width` wide and stands from `base_y` up to `top_y`. Its lowest part has the slice's alpha. Alpha is how much a sheet hides what is behind it. Each sheet takes a share of the bank's opacity, so that all the sheets together hide the same amount as the whole bank does: about 0.095 with the defaults (0.7 spread over 12 sheets). Over the top `feather` units, the alpha falls to 0. Each sheet's texture slides and wobbles at its own speed and phase. A hash (a fixed scramble of numbers, the same every time) of the sheet's number and `seed` sets each one. Nothing is stored between frames. Every call works everything out from the block you pass in.

## How to add it

1. **Make the noise once, at load.** `sh4der_mist_noise(noise, 64, 64, seed)` fills a `uint8_t` array with soft cloud, one byte for each texel (a texel is one pixel of a texture). 0 is clear, 255 is thick. It returns 1, or 0 for a bad argument, and writes nothing in that case. Pack those bytes as the alpha of your 64 x 64 texture, with the fog colour in the other bits. Load it into video memory with your own texture code.

   ```c
   static uint8_t noise[64 * 64];
   sh4der_mist_noise(noise, 64, 64, 1u);
   ```

2. **Set up the bank.** `sh4der_mist_t bank; sh4der_mist_init(&bank);` gives the defaults: a 6 m wide bank, 0 to 3 m high, 12 m deep, running along +z. Then change the fields you need: `x`, `z` (the centre of the near face, the end of the bank where sheet 0 stands), `dir_x`, `dir_z` (the direction the sheets are stacked along, in the ground plane), `half_width`, `base_y`, `top_y`, `feather`, `depth`, `opacity`, `near_fade`, `tile`, `slices`, `seed`.
3. **Check the block.** `if (!sh4der_mist_valid(&bank)) { /* fix it */ }`. This checks that every field is a real number (not infinity, and not NaN, "not a number") and is in range. The limits are listed under Settings. `sh4der_mist_slice` returns 0 for an invalid block, so check the block once after you edit it.
4. **Each frame, for each sheet.** Count `i` from 0 to `bank.slices - 1`:

   ```c
   sh4der_mist_vtx_t v[SH4DER_MIST_SLICE_VERTS];
   unsigned n = sh4der_mist_slice(&bank, i, time_s, eye, v);
   ```

   `time_s` is the time in seconds. `eye` is the camera's position as a `float[3]`. The call returns 6 (`SH4DER_MIST_SLICE_VERTS`) when the sheet is to be drawn, and 0 when there is nothing to draw. It writes nothing when it returns 0. It returns 0 for a sheet the eye is level with or behind, for a sheet that has faded to nothing, and for a bad input.
5. **Project and check.** Project each `v[k]` (x, y, z) into the screen with your own camera. Take `v[k].u` and `v[k].v` as the texture coordinate, and `v[k].alpha` as the vertex alpha. Test each triangle with `sh4der_tri_area_ok(a, b, c, near_z, SH4DER_GUARD_MIN_AREA2)` before you send it.
6. **Send it.** The six vertices make one strip of four triangles: (0, 1, 2), (1, 2, 3), (2, 3, 4), (3, 4, 5). Send them in the see-through (translucent) list, with your compiled header. The header holds these settings:

- **The noise texture.**
- **A blend that mixes each sheet with the picture behind it.** The sheet's alpha is its share, and the picture behind keeps the rest. In the PVR's terms this is source alpha / inverse source alpha (see [Blend](../glossary.md) in the glossary).
- **Depth test on.** Anything nearer than a sheet hides it.
- **Depth write off.** The sheet does not record its distance, so things behind it still show through.
- **Culling off.** Culling is the skipping of faces that point away from the camera. With it off, both faces of a sheet are drawn, so a sheet shows from either side.

The vertex colour is the fog colour. The vertex alpha is `v[k].alpha`.

The module does not sort the sheets. The sorting that the Dreamcast's graphics chip (the PVR) does for see-through shapes puts them in order along with the rest of the scene.

## Variants

- **A thinner or thicker bank:** change `slices` (1 to 16). Fewer sheets cost less fill and look less dense.
- **A moving bank:** change `half_width`, `top_y`, `depth` or `opacity` over time in your own code. Each call works from the block, so the bank can grow, shrink or thin out with no state kept.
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
| `seed` | 1 | Any number: another seed gives another movement |

`sh4der_mist_valid` checks every field, and it also requires that every number is finite (not infinity and not NaN). The limits are these. "Size" means the number without its sign.

- `x`, `z`, `base_y`, `top_y`: each no bigger than 1,000,000 in size. `top_y` must be above `base_y`.
- `dir_x`, `dir_z`: each no bigger than 2 in size. Their squared length must be between 0.81 and 1.21, which is a direction within 10 % of unit length.
- `half_width`: above 0, and no bigger than 100,000.
- `depth`: 0 or more, and no bigger than 100,000.
- `feather`, `near_fade`: no bigger than 100,000. A negative value means none.
- `opacity`: from 0 to 1.
- `drift`, `seethe`, `seethe_rate`: each no bigger than 1,000.
- `tile`: from 0.01 up to 100,000.
- `slices`: from 1 to 16.
- `seed`: any number is valid.

## Pitfalls

- **A sheet that the eye is level with, or has passed, is not drawn.** `sh4der_mist_slice` returns 0 for it. The check measures along the bank's own direction, not along the camera's view.
- **A sheet that reaches behind the near plane is not cut.** The near plane is the closest distance the camera draws. A wide sheet close to the camera comes back whole. Your own clipper must deal with the part behind the near plane. The area test in step 5 (`sh4der_tri_area_ok`) does not cut anything. It drops a triangle that has no area on screen.
- **Check the block after you edit it.** An invalid block makes every sheet come back 0, with no message. Call `sh4der_mist_valid` after a change.
- **Keep the time small.** A time so large that the texture position overflows makes the call return 0. Wrap the time in your own code.
- **Make the noise once, at load.** `sh4der_mist_noise` is a setup call. Do not call it every frame.
- **Fill is the cost.** Fill is the work of colouring each pixel a shape covers. Every sheet covers its whole area on screen, so a bank that fills the view is many full-screen see-through layers. Keep the bank low and partial: a band across the scene, not a wall across the view. Or use fewer sheets.
- **Turn depth writing off and blending on.** Depth writing is the graphics chip's record of how close each pixel is. If a sheet wrote depth, it would hide things behind it that should show through it.

## Related

- [Drifting specks [motes]](motes.md): small dust and embers for the same air.
- [Names](names.md): every effect's name and which genre it sits in.
- [Genre: water and weather](../start-here/genre-water-and-weather.md): where a mist bank fits among the water and weather effects.
- [Budgets](../limits/budgets.md) and [recommended limits](../limits/recommended-limits.md): how many layers a frame can pay for.
- [Glossary](../glossary.md): the drawing terms used here.
