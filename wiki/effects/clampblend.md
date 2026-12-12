---
title: "Colour Clamp and Screen Blend: a Floor and a Ceiling on Every Pixel"
tags: [effect, clampblend, colour-clamp, screen-blend, blend, grade, glow, routine]
updated: 2026-12-07
sources: [include/sh4der_clampblend.h, test/clampblend_test.c, demo/pvrhacks/ph_clamp.h, demo/pvrhacks/ph_s9.c, wiki/reference.md "The clampblend effect", wiki/research/pvr-fixed-function-hacks.md]
---
# Colour Clamp and Screen Blend: a Floor and a Ceiling on Every Pixel

**What you will learn:** how to hold every pixel of the world between a darkest and a brightest colour with no work per pixel on the SH-4, how to tint and limit shadows with the same two settings, how to draw glows that add up softly instead of clipping to a flat patch, and how to subtract one colour from the picture with three layers; the calls in order; and what goes wrong when a step is off.
**For:** a programmer who wants a film-print grade, tinted shadows, neon or lamp glows that overlap, or a bright pass that keeps only the brightest light.

> **In plain words.** After the PVR works out a polygon's colour at a pixel, and before it mixes that colour with the screen, it can hold each channel between a floor and a ceiling. The floor and the ceiling are two settings for the whole frame, and each polygon chooses whether it obeys them. On the world's polygons a dark blue floor lifts every black to night blue and a ceiling a little under white softens every highlight, like a print of a film. On a shadow (a black polygon blended by its alpha) the floor's colour tints the shadow and the ceiling's alpha limits how dark it can get. The blend also has three choices no other effect in the library uses: **screen**, which brightens without ever clipping, so glows that overlap approach white softly; **multiply**; and **invert**. Invert, add, invert again subtracts a colour from the picture. In the NEON STREET scene of the PVR hacks disc, a night street with neon signs and moving cars runs through each of these.

## Try this first

These are the header's defaults (README "Clampblend tuning"):

| Setting | Value |
|---|---|
| `SH4DER_CLAMPBLEND_FILM_FLOOR` | `0x00141414`: every channel at least 0.08, alpha 0 |
| `SH4DER_CLAMPBLEND_FILM_CEIL` | `0xa6ebebeb`: every channel at most 0.92, alpha at most 0.65 |
| Glows | `SH4DER_CLAMPBLEND_SCREEN`, clamp off |
| `SH4DER_CLAMPBLEND_GLOW_SIDES` | 16 corners round a glow's core and round its rim |

1. At load, compile the world's header with the clamp on: `sh4der_clampblend_hdr(&world, PVR_LIST_OP_POLY, 0, 0, 1)`, and the glow's: `sh4der_clampblend_hdr_named(&glow, SH4DER_CLAMPBLEND_SCREEN, 0)`.
2. After `pvr_init`, while no render runs: `sh4der_clampblend_set(SH4DER_CLAMPBLEND_FILM_FLOOR, SH4DER_CLAMPBLEND_FILM_CEIL)`.
3. Each frame, draw the world under `world` and each glow under `glow` with `sh4der_clampblend_glow`.

Header: [sh4der_clampblend.h](../../include/sh4der_clampblend.h). The test program is `test/clampblend_test.c`, run by `make test`. The client is the NEON STREET scene of the PVR hacks disc (`demo/pvrhacks/ph_s9.c`, the street and the check's model in `ph_clamp.h`). Guide: [Genre guide: light and glow](../start-here/genre-light-and-glow.md).

## What it does

### The colour clamp

For each pixel of a polygon whose header has the clamp on, the PVR does this to each of A, R, G and B, after the texture, the vertex colour and the offset colour, and before fog and the blend:

`c = max(min(c, ceiling), floor)`

The floor and the ceiling are two registers (`PVR_COLOR_CLAMP_MIN` and `PVR_COLOR_CLAMP_MAX`), one pair for the whole frame. KallistiOS has no call for them: `sh4der_clampblend_set` writes them and `sh4der_clampblend_get` reads them back. `sh4der_clampblend_clamp(argb, floor, ceil)` is the same rule on the SH-4.

| Where the clamp is on | What the floor does | What the ceiling does |
|---|---|---|
| The world's polygons | Lifts every black to the floor's colour | Softens every white to the ceiling's colour |
| A shadow: black, blended by its alpha (`SH4DER_CLAMPBLEND_SHADE`) | Its colour becomes the shadow's tint | Its alpha is the darkest the shadow can get |

A shadow keeps a soft edge because its rim has alpha 0, and the floor's alpha is 0 too.

### The blends

A translucent polygon's colour s is mixed with the colour d already on the screen as s x (source factor) + d x (destination factor), per channel. There are eight factors (`SH4DER_CLAMPBLEND_ZERO` to `SH4DER_CLAMPBLEND_INV_DST_A`, in the same order as KallistiOS's `PVR_BLEND_` codes). "The other colour" is d for the source factor and s for the destination factor. `sh4der_clampblend_pair` gives the two factors of a named blend:

| Named blend | Source factor | Destination factor | Result per channel |
|---|---|---|---|
| `SH4DER_CLAMPBLEND_SCREEN` | one | 1 minus the other colour | s + d (1 - s): brighter, never past white |
| `SH4DER_CLAMPBLEND_MULTIPLY` | zero | the other colour | d x s |
| `SH4DER_CLAMPBLEND_INVERT` | 1 minus the other colour | zero | 255 - d on a white polygon |
| `SH4DER_CLAMPBLEND_ADD` | one | one | s + d, held at 255 |
| `SH4DER_CLAMPBLEND_SHADE` | the polygon's alpha | 1 minus the polygon's alpha | s a + d (1 - a) |

**Subtract** is three full-screen layers: invert, add s, invert again. It leaves max(d - s, 0) in each channel, so only what is brighter than s survives: a bright pass. `sh4der_clampblend_subtract(dst, s)` is the result on the SH-4.

## When to use it

- A film-print grade on the whole world for nothing per pixel: night blue blacks, soft whites.
- Shadows that are never fully black and carry a colour (red shadows for a horror scene, indigo for a night).
- Glows round lamps, signs and headlights that overlap without turning into a flat white patch.
- A bright pass for a glow made from the picture, kept to a small render target.
- Not for a grade on part of the screen only: the floor and the ceiling are the whole frame's.
- A grade that changes every frame (a fade from one grade to another) costs a wait for the last render each frame it moves: the registers may change only while no render runs, so the SH-4 cannot build the next frame while the PVR draws the last. Keep such fades short.

## How to add it

What you need: one compiled header for each kind of polygon. No video memory and no texture.

### At load

1. `sh4der_clampblend_hdr(&world, PVR_LIST_OP_POLY, 0, 0, 1)` for the world (the opaque list keeps its own blend and depth).
2. `sh4der_clampblend_hdr_named(&shade, SH4DER_CLAMPBLEND_SHADE, 1)` for the shadows.
3. `sh4der_clampblend_hdr_named(&glow, SH4DER_CLAMPBLEND_SCREEN, 0)` for the glows.
4. For a subtract: `sh4der_clampblend_hdr_named(&inv, SH4DER_CLAMPBLEND_INVERT, 0)` and `sh4der_clampblend_hdr_named(&add, SH4DER_CLAMPBLEND_ADD, 0)`.

### When the grade changes

5. Wait until no render runs (`sh4der_pvrx_wait_idle()`), then `sh4der_clampblend_set(floor, ceil)`. A wait for the PVR to be ready for the next frame is not enough: the last frame may still be rendering, and it would pick up the new values half way down the screen.

### Each frame

6. The world in the opaque list under `world`.
7. In the translucent list: the shadows under `shade`, every vertex black with the shadow's depth as alpha and alpha 0 on the rim.
8. The glows under `glow`: `sh4der_clampblend_glow(rec, SH4DER_CLAMPBLEND_GLOW_SIDES, cx, cy, r_core, r_edge, z, core, edge)` writes two strips (a filled core, then a ring out to a black rim) for one header.
9. A subtract last: three full-screen quads (white under `inv`, the colour s under `add`, white under `inv`), each a little nearer than the one before when the chip sorts the translucent list.

### Code sketch

```c
#include "sh4der_clampblend.h"
#include "sh4der_pvrx.h"

static pvr_poly_hdr_t world, glow;
static sh4der_sqsend_rec_t rec[3u * SH4DER_CLAMPBLEND_SIDES_MAX + 2u] __attribute__((aligned(32)));

void grade_load(void) {
    sh4der_clampblend_hdr(&world, PVR_LIST_OP_POLY, 0, 0, 1);
    sh4der_clampblend_hdr_named(&glow, SH4DER_CLAMPBLEND_SCREEN, 0);
    sh4der_pvrx_wait_idle();
    sh4der_clampblend_set(SH4DER_CLAMPBLEND_FILM_FLOOR, SH4DER_CLAMPBLEND_FILM_CEIL);
}

/* inside the translucent list, after the world */
void lamp_glow(float x, float y, float z, float r) {
    const unsigned n = sh4der_clampblend_glow(rec, SH4DER_CLAMPBLEND_GLOW_SIDES, x, y, 0.4f * r, r, z,
                                              0xffffd09au, 0xff000000u);

    if (!n) return;
    pvr_prim(&glow, sizeof glow);
    pvr_prim(rec, n * sizeof rec[0]);
}
```

## Settings

| Name | Value | What it does |
|---|---|---|
| `SH4DER_CLAMPBLEND_OPEN_FLOOR` | `0x00000000` | No floor: the clamp leaves every colour as it is |
| `SH4DER_CLAMPBLEND_OPEN_CEIL` | `0xffffffff` | No ceiling |
| `SH4DER_CLAMPBLEND_FILM_FLOOR` | `0x00141414` | The film print's floor: 0.08 of each colour channel, alpha 0 |
| `SH4DER_CLAMPBLEND_FILM_CEIL` | `0xa6ebebeb` | The film print's ceiling: 0.92 of each channel; alpha 0.65, a shadow's darkest |
| `SH4DER_CLAMPBLEND_GLOW_SIDES` | `16u` | A glow's corners round its core and round its rim |
| `SH4DER_CLAMPBLEND_SIDES_MAX` | `32u` | `sh4der_clampblend_glow` refuses more corners than this |

## Variants

The NEON STREET scene has these as its grades (X steps through them):

| Variant | Floor | Ceiling | What you see |
|---|---|---|---|
| Clamp off | `0x00000000` | `0xffffffff` | The street as drawn, hard blacks, full-depth shadows |
| Film print | `0x00141414` | `0xa6ebebeb` | Blacks lifted a little, whites softened, shadows at most 0.65 deep |
| Indigo night | `0x00221040` | `0xc8fff0dc` | Night blue blacks and indigo shadows, warm whites |
| Red shadows | `0x004c0000` | `0xe0ffffff` | Every shadow and dark corner red |
| Faded print | `0x003c3446` | `0x99beb8b0` | Milky blacks, dull whites, pale shadows: an old photograph |

Other variants:

| Variant | What changes |
|---|---|
| Add glows | `SH4DER_CLAMPBLEND_ADD` in place of screen: overlapping glows clip to flat white. |
| Any pair of factors | `sh4der_clampblend_hdr` with your own source and destination factors; the scene's left and right keys walk all 64. |
| Bright pass | The subtract over the whole screen: only the neon and the lamps stay. |
| A grade fade | Move the floor and the ceiling a step per frame, each step after a wait for the last render. The NEON STREET scene fades over 0.6 seconds. |

## What each mistake looks like

| Mistake | What you see |
|---|---|
| The clamp on for a glow | The floor lifts the glow's black rim, so the whole square or disc shows as a tinted patch. |
| A shadow drawn with the multiply blend and a ceiling under white | The ceiling darkens the shadow's white rim, so the shadow's whole shape shows as a grey patch. |
| The registers written while a render runs | The top of the screen has the old grade and the bottom the new one for a frame. |
| The subtract's three layers at one depth on a sorted list | The chip may draw them in any order: the picture goes negative or flat. |
| The floor's alpha above 0 | Every shadow's rim gets that alpha, so the shadows lose their soft edge. |

## Pitfalls

- **The registers are the whole frame's.** Every polygon with the clamp on obeys the same floor and ceiling. Two grades in one frame need two kinds of polygon: one with the clamp, one without.
- **Wait for the render, not for the ready state.** The frame loop's usual wait returns when the PVR can take the next frame's lists, while it may still be drawing the last frame. Call `sh4der_pvrx_wait_idle()` before `sh4der_clampblend_set`.
- **Keep each floor byte at or under its ceiling byte.** What the chip does with a floor over the ceiling has not been read back.
- **The clamp comes before fog.** Fog still reaches its own colour in the distance, past the floor and the ceiling.
- **KallistiOS's name for the destination factor.** As a destination factor, the code `PVR_BLEND_DESTCOLOR` means the polygon's own colour, and `PVR_BLEND_INVDESTCOLOR` 1 minus it. `sh4der_clampblend_pair` gives the right codes for you.
- **The blend's buffer select bits.** The header's blend has bits that pick a second colour buffer. They race the tile's write-out: leave them off.
- **The subtract costs three full-screen layers.** Keep it to a small render target, or to a few seconds on the whole screen.
- **Turn dithering off only to read the picture back.** On screen the dither does no harm.

## Related

- [Film Negatives: the Picture Inverted by One Polygon's Blend](negative.md): the invert blend on its own, with fades, one channel and colour-negative film.
- [Bloom and God Rays](glow.md): a glow made from the picture, which the bright pass can feed.
- [Eye Adaptation and Colour Grading](look.md): grades drawn as layers over the screen, for what the clamp cannot do.
- [PVR fixed-function hacks](../research/pvr-fixed-function-hacks.md): the research page this effect comes from.
- [Genre guide: light and glow](../start-here/genre-light-and-glow.md).
