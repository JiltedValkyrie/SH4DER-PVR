---
title: "Forward+ shading on the PVR2: what the chip can and cannot do"
tags: [method, pvr, light, hardware, fplus]
updated: 2026-12-06
sources: [demo/psm/PVR_FEATURES.md, demo/psm/POLLY2_NOTES.md, wiki/glossary.md, include/sh4der_pvrx.h, include/sh4der_normalmap.h]
---
# Forward+ shading on the PVR2: what the chip can and cannot do

**What you will learn:** what the Dreamcast's graphics chip (the PowerVR2, called the PVR here) does with each triangle and each pixel, and which "many lights" routes it can carry.
**For:** anyone planning lights, and anyone who asks whether the PVR can light a pixel once per light.

The PVR does not run a light program on each pixel. It sorts each triangle into little 32 by 32 pixel squares ([tiles](../glossary.md)) and paints each pixel with the texture, colour, fog and blend that the triangle asks for. A light that moves has to be worked out by the main processor ([SH-4](../glossary.md)) and sent again, or be fitted into one of the chip's few tricks. This page says which tricks exist and what each can and cannot do. The design that would use it is [Tiled point lights](../effects/fplus.md). Document references are in `demo/psm/PVR_FEATURES.md`.

## What the chip does

The tile accelerator (the [TA](../glossary.md)) sorts each triangle into the tiles its screen area touches. Then the depth and coverage unit walks one tile's list at a time, and the texture and shading unit colours what passes. The SH-4 does not sort triangles. The TA writes each tile's list to video memory, and the sources here show no way to read the sort back (the notes in `demo/psm/PVR_FEATURES.md` cover only the depth buffer).

- A tile is 32 by 32 pixels. A 640 by 480 screen is 20 by 15 tiles.
- A region array is the table with one entry for each tile. The chip reads it to find out which lists to draw in that tile.
- The depth buffer lives on the chip, one per tile. No register writes it to memory.
- Translucent polygons are sorted per pixel inside a tile, or drawn in the order sent.
- The SH-4 can write the tile table itself (the region array above). That is how a small render target gets a tile cut: the table ends after the tiles the target covers.

**What the SH-4 can know:** the grid and the tile table it wrote; its own vertices, so any tile test it works out for itself (a cull, a cut, a rectangle); and the TA's error counts for a frame, which the [pvrx](../effects/pvrx.md) layer reads.

**What the sources do not show it can read back:** which triangle went into which tile list, and a tile's depth after it is drawn (the depth part is reasoned from the sources rather than stated by them, as the depth buffer entry in `demo/psm/PVR_FEATURES.md` marks).

## The fog table

The fog table is indexed by the pixel's own 1/w, which is its depth from the eye. Only depth from the eye, never a light's distance.

- The table has 128 entries, and the result is one blend factor per pixel that mixes the pixel toward **one** fog colour.
- Per-vertex fog takes the blend factor from the alpha (the see-through value) of the offset colour instead. The offset colour is a second colour carried by each vertex, which the chip adds after the texture (see the [glossary](../glossary.md)). It is still a blend toward the same fog colour.
- The table can be reloaded between renders, but not while something is drawing.

So the fog table is a per-light falloff only for a light sitting at the eye. The [torch](../effects/torch.md) works this way. For a light anywhere else the index is the wrong distance.

## Which to pick: routes for a light per pixel

| Route | What it gives per pixel | Limit |
|---|---|---|
| Fog table | A blend by depth from the eye | Eye-centred lights only |
| Bump unit | A brightness from a texel's two angles against one light angle | The light is one value per triangle (the last vertex's offset colour, not interpolated). A moving light needs a new value on each triangle, which is a resubmission. |
| Modifier volumes | A 1-bit flag per pixel inside a closed volume, or an intensity factor | Intensity mode gives one factor for the whole volume (Sega's PowerVR documentation, section 3.4.5, gives this). |
| Texture or blend passes | Whatever the texture holds, the same for each light | Each light is another pass over the geometry |

The library does not use modifier volumes. The project's owner decided this, and the chip notes in `demo/psm/PVR_FEATURES.md` record the decision with no reason given.

There is no general route. A per-light falloff per pixel comes free only from the eye-centred fog. A per-light angle on a bump map costs a new value on each triangle. A volume is geometry too. Re-rendering the same list with another fog table is not in the library.

## Sending a light's geometry again

Each moving light costs another send of its vertices and another fill of the screen area it covers. A fill is paid for every pixel it touches, and overdraw (a pixel drawn twice) adds to it. Each resubmitted light also adds objects to the TA's lists; if a frame overflows the TA's bins (the space in video memory that holds the TA's list for each tile), it loses what was sent last. Check with [pvrx](../effects/pvrx.md)'s overflow counts, and give `pvr_init` larger bins if needed. The vertex send routes are in [Store-queue vertex submit](sq-vertex-submit.md).

The library keeps lights static ([static lights](static-lights.md)), so each frame resubmits only the few lights that must move.

## The bump unit against our normal map

The bump unit turns two texel angles and one light angle into a brightness per pixel. Our normal-map method does not use it, for these reasons:

1. **The light is per triangle.** A moving light close to a large floor changes its angle across the floor, and the unit cannot show that across one triangle. Our method lights each vertex on the SH-4 and blends grey passes per cell (a grey pass is one more drawing of the cell with one grey map, a picture of shades of grey, added on top; see the [normal map](../effects/normalmap.md) and `include/sh4der_normalmap.h`).
2. **A moving light means a new light value on every triangle each frame.** For a light that stays put, the bump unit is a fine choice.
3. **The traps.** From skmp's reading of a computer model of the chip (skmp is an outside developer whose model is polly2-rtl; the notes are in `demo/psm/POLLY2_NOTES.md`), a bump polygon keeps its light across tiles until another polygon sets one, so always set the Offset bit (the switch that turns on the offset colour) on bump polygons. Sega's errata says a non-twiddled bump map hangs the chip. A later reading from skmp's model says the hang needs bilinear filtering, so keep a bump map twiddled (stored in the chip's interleaved pixel order; see the [glossary](../glossary.md)), or point sampled (each pixel takes one texel's value, with no blending between neighbouring texels; see the [bump compare chain](../shadows/bump-compare-chain.md)).
4. **No offset on a bump texel.** From skmp's reading of the chip's model (`demo/psm/POLLY2_NOTES.md`), no offset is added to a bump texel, and the unit's output replaces the texel as the light, so a bump layer adds no ambient on its own.

The trade: the bump unit makes one textured pass; our method makes several grey passes per lit spot, and in return the light moves smoothly across each cell.

How far each part has been proven is on the [maturity page](../status/maturity.md).

## Related

- [Tiled point lights](../effects/fplus.md): the design that uses this page.
- [Static lights](static-lights.md)
- [Normal map](../effects/normalmap.md)
- [Bump compare chain](../shadows/bump-compare-chain.md)
- [Store-queue vertex submit](sq-vertex-submit.md)
- [pvrx](../effects/pvrx.md)
