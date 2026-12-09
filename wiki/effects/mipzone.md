---
title: "Zone Hand-Over for Mip-Level Masks: One Ground Passed from Place to Place"
tags: [effect, mipzone, mipmask, mip-levels, ground, texture, routine]
updated: 2026-12-08
sources: [include/sh4der_mipzone.h, test/mipzone_test.c, include/sh4der_mipmask.h, demo/convoydash/cv_world.c]
---
# Zone Hand-Over for Mip-Level Masks: One Ground Passed from Place to Place

**What you will learn:** how to move a ground drawn with mip-level masks from one place's pictures to the next place's (grass plains to dunes, say) with one texture in video memory and no second ground pass; the calls in order; the settings; and what goes wrong when a step is off.
**For:** a programmer who already draws ground with [mip-level masks](mipmask.md) and wants the scenery to change as the player travels.

> **In plain words.** With mip-level masks, each mip level of the ground's texture is its own picture, and the PVR shows the large levels near the camera and the small ones far away. So if the small levels hold the next place's ground, the next place is what you see on the horizon. To arrive there, give the levels to the next place one at a time, smallest first, and nudge the mip bias between the swaps so the edge creeps toward the camera instead of jumping.

## Try this first

These are the header's defaults:

| Setting | Value |
|---|---|
| `SH4DER_MIPZONE_FAR` | `4u`: before the roll-in, levels 4 and smaller show the next zone (16 x 16 and down, of a 256 x 256 texture) |
| `SH4DER_MIPZONE_BIAS_STEPS` | `4u`: the bias goes through codes 4, 5, 6, 7, then the next level changes hands |

1. At load, fill a whole mipmapped texture in RAM for every zone (`sh4der_mipmask_index`), and load the first zone's into video memory.
2. Early in a zone, with the PVR idle, blend each small level toward the next zone a little each frame: `sh4der_mipzone_mix_level(buf, this_zone, next_zone, 256, level, t)` for levels 4 to 8, then `sh4der_mipzone_copy_level(vram, buf, 0, 256, level, 0, words)`. `t` runs from 0 to 256.
3. Near the zone's end, call `sh4der_mipzone_roll(p, SH4DER_MIPZONE_FAR, &cut, &bias)` each frame with `p` running from 0 to 1. Compile the ground's header with `bias` (`sh4der_mipmask_hdr`). Whenever `cut` has gone down by one, copy that level from the next zone's texture: `sh4der_mipzone_copy_level(vram, next_zone, 1, 256, cut, first, count)`.
4. At `p` = 1 the cut is 0 and the bias is back at 4: the texture in video memory is the next zone's, whole. Start again with the zone after it.

Header: [sh4der_mipzone.h](../../include/sh4der_mipzone.h). The test program is `test/mipzone_test.c`. The client is the game Convoy Dash (`demo/convoydash/cv_world.c`, `cv_world_sync`).

## What it does

### Why the bias and the swap go together

The mip bias multiplies the value the PVR picks a level from, a quarter of a level per code. Raising it from 4 (1.00) brings every band between levels nearer to the camera. At code 8 (2.00) each band would sit exactly where the next larger level's band sat at code 4. So the roll-in goes 4, 5, 6, 7, and at the moment it would reach 8 it does two things at once instead: it gives the next larger level the next zone's picture, and it sets the bias back to 4. The edge between the two zones stays where it was, and the walk starts again one level nearer.

| Step | Cut (first level showing the next zone) | Bias code | Where the edge is, in texels of level 0 per pixel |
|---|---|---|---|
| 0 | 4 | 4 | 16 |
| 1 | 4 | 5 | 12.8 |
| 2 | 4 | 6 | 10.7 |
| 3 | 4 | 7 | 9.1 |
| 4 | 3 | 4 | 8 |
| ... | ... | ... | ... |
| 15 | 1 | 7 | 1.1 |
| 16 | 0 | 4 | everywhere |

`sh4der_mipzone_edge(cut, bias)` gives the last column.

### What each call writes

| Call | What it does |
|---|---|
| `sh4der_mipzone_level_words(side, level)` | The 16-bit words in one level. |
| `sh4der_mipzone_mix565(a, b, t)` | Two RGB565 colours blended, `t` from 0 to 256. |
| `sh4der_mipzone_mix_level(out, a, b, side, level, t)` | One level blended between two whole textures, into a buffer of the level's own words. |
| `sh4der_mipzone_copy_level(dst, src, src_whole, side, level, first, count)` | Part or all of one level into a whole texture. `dst` may be video memory. `src_whole` is 1 when `src` is a whole texture and 0 when it is the level's own words. |
| `sh4der_mipzone_roll(p, far, &cut, &bias)` | The cut and the bias code for a progress of 0 to 1. |
| `sh4der_mipzone_edge(cut, bias)` | Where the edge between the zones lies. |

## Variants

- **A longer or shorter dawn.** The blend of the small levels can take any time; it writes 341 words of a 256 x 256 texture.
- **A different far cut.** A `far` of 5 keeps one more level for the current zone, so the next zone starts further off and the roll-in has four more steps.
- **Large levels in parts.** The largest level of a 256 x 256 texture is 65,536 words. Copy it over several frames with `first` and `count`. Texels are stored in twiddled order, so a part-copied level shows as a pattern of small squares for those frames.

## Pitfalls

- **Write video memory while no render reads the texture.** After the wait for the last frame and before the next scene. A copy during a render gives one frame that shows part of each picture.
- **The bias alone cannot finish the roll-in.** Its largest code, 15, is 3.75, under two levels. The levels have to change hands.
- **The bias moves every band.** While it is above 4, the current zone's own levels also sit a little nearer than usual. Keep each zone's neighbouring levels close in look, so this does not show.
- **Each step is a visible move of the edge**, about a tenth of its distance. Give the roll-in enough travel that the steps read as motion.
- **Match the sky.** The smallest levels are the horizon's colour. Blend the sky's lowest band with the same `t` as the small levels.
- Everything in [the mip-level masks page](mipmask.md) still holds: one texture mapping for the whole ground, a flat ground, a texture loaded from its first byte.
