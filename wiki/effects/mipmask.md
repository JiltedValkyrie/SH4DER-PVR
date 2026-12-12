---
title: "Mip-Level Masks and 2-D Curves: Ground That Changes with Distance, Beams Shaped by a Table"
tags: [effect, mipmask, mip-levels, 2d-curve, ground, beam, texture, routine]
updated: 2026-12-08
sources: [include/sh4der_mipmask.h, test/mipmask_test.c, demo/pvrhacks/ph_mip.h, demo/pvrhacks/ph_s10.c, wiki/reference.md "The mipmask effect", wiki/research/pvr-fixed-function-hacks.md]
---
# Mip-Level Masks and 2-D Curves: Ground That Changes with Distance, Beams Shaped by a Table

![A hover car on sand, its headlight beams striped across the ground, with grass at the near edge and a low sun](../images/mipmask.png)

**What you will learn:** how to make ground that turns from one material to another as it recedes (grass near the camera, sand further out, haze at the horizon) with no work per vertex on the SH-4, and how to give a headlight's beam any shape (slats, rays, rings) with one quad and a small table; the calls in order; the settings; and what goes wrong when a step is off.
**For:** a programmer with open ground, a racing or flying scene, or lamps that throw light on a floor.

> **In plain words.** A mipmapped texture holds the same picture at nine sizes, and for each pixel the PVR picks the size whose texels are about as big as the pixel. The picked size (the mip level) grows with distance and with a slanting view. Nothing says the nine sizes must show the same picture. Put grass in the biggest, sand in the middle ones and the horizon's colour in the smallest, and the ground changes material by itself as it recedes. The second trick is a texture used as a table. Give a beam's quad a u that runs across the beam and a v that runs along it. The PVR interpolates both for every pixel and reads the table at that place, so the beam's light can have any shape the table holds. In the DUSK CONVOY scene of the PVR hacks disc, three hover craft race over grass and sand toward a low sun, their headlights throwing slatted beams.

## Try this first

These are the header's defaults (README "Mipmask tuning"):

| Setting | Value |
|---|---|
| Ground texture | 256 x 256 RGB565, twiddled, mipmapped: nine levels |
| `SH4DER_MIPMASK_BIAS_ONE` | `4u`, the mip bias code that leaves the level as it is |
| `SH4DER_MIPMASK_CURVE_TEX` | `64u`, the beam table's side |
| `SH4DER_MIPMASK_SPREAD` | `0.45f`, a beam's half width at its reach, over its reach |
| `SH4DER_MIPMASK_STEPS` | `4u`, the beam table's levels above black (0 for smooth) |

1. At load, fill each level of a 256 x 256 texture with its own picture (`sh4der_mipmask_fill`, or your own loop through `sh4der_mipmask_index`), load all `sh4der_mipmask_bytes(256)` bytes, and compile the ground's header with `sh4der_mipmask_hdr(&hdr, tex, 256, SH4DER_MIPMASK_BILINEAR, SH4DER_MIPMASK_BIAS_ONE, 1)`.
2. Each frame, draw the ground in the opaque list with that header. Its u and v run across the world at a fixed rate (one copy of the texture every few metres).

Header: [sh4der_mipmask.h](../../include/sh4der_mipmask.h). The test program is `test/mipmask_test.c`, run by `make test`. The client is the DUSK CONVOY scene of the PVR hacks disc (`demo/pvrhacks/ph_s10.c`, the scene and the check's expected results in `ph_mip.h`). Guide: [Genre guide: surfaces and materials](../start-here/genre-surfaces-and-materials.md).

## What it does

### Mip levels as pictures

A mipmapped 16-bit texture of side 2^n holds n + 1 levels, from 1 x 1 up to the full size, one after another in video memory. The PVR picks one level per pixel from how fast u and v change across the screen, which it works out once per polygon and scales by each pixel's depth:

| Where the pixel is | How fast u and v change | Level picked |
|---|---|---|
| Ground at the camera's feet | slowly: one texel per pixel or less | 0, the full size |
| Ground a little further | faster: a few texels per pixel | 1 to 3 |
| Ground near the horizon, or seen at a grazing angle | very fast | the smallest levels |

Each level is its own picture, so the picked level shows as a change of material. The bands of each level stay at a fixed distance from the camera while the ground slides under them.

`sh4der_mipmask_offset(side, level)` gives a level's byte offset, `sh4der_mipmask_index(side, level, x, y)` the 16-bit word of texel (x, y) in it (twiddled), and `sh4der_mipmask_fill` paints a whole level one colour.

### The 2-D curve

`sh4der_mipmask_beam` makes one quad on the ground from a lamp's place and its forward and right axes. Its u runs from 0 at the left edge to 1 at the right, and its v from 0 at the lamp to 1 at the reach. Because the quad lies flat and u and v are tied to its world shape, the PVR's interpolation is exact. `sh4der_mipmask_curve_table` writes a 64 x 64 table of the light at every (u, v): a cone that fades with distance, times the shape.

| Shape | What the beam looks like |
|---|---|
| `SH4DER_MIPMASK_SOFT` | a smooth cone, brightest along its middle |
| `SH4DER_MIPMASK_SLAT` | the cone cut into `SH4DER_MIPMASK_SLATS` bright bars and dark gaps |
| `SH4DER_MIPMASK_RAY` | `SH4DER_MIPMASK_RAYS` thin rays fanning out from the lamp |
| `SH4DER_MIPMASK_RING` | `SH4DER_MIPMASK_RINGS` bright and dim bands along the beam |

The beam is drawn in the translucent list, added to what is under it, through `sh4der_mipmask_curve_hdr`. The vertex colour tints the beam and the vertex alpha sets its strength.

## When to use it

- Open ground seen far away: a field, a desert, a sea of ice, a runway. The detail near the camera fades to a plain colour at the horizon with no fog pass and no vertex colours.
- A grazing-angle mask: the same texture shows a different picture when it is seen edge on.
- Headlights, torches, searchlights and stage lights with a shaped beam: slats from a grille, rays from a lens, rings from a lamp's reflector.
- A hidden picture or a message that shows only at one distance.
- Not for a texture drawn into a render target at run time: a render target has no mip levels.

## How to add it

What you need: one mipmapped texture for the ground (174,768 bytes at 256 x 256: `sh4der_mipmask_bytes(256)`), and one 64 x 64 texture (8 KB) per beam shape.

### At load

1. Fill the ground's texture in RAM: for each level, from 0 (the full size) to `sh4der_mipmask_levels(256) - 1` (1 x 1), write its picture through `sh4der_mipmask_index`. Pack colours with `sh4der_mipmask_565`.
2. Load it whole with `pvr_txr_load`, from its first byte: the levels and the few bytes before the smallest one are all part of the texture.
3. Compile the ground's header with `sh4der_mipmask_hdr(&hdr, tex, 256, mode, bias, 1)`.
4. For each beam shape, `sh4der_mipmask_curve_table(table, 64, shape, SH4DER_MIPMASK_SPREAD, SH4DER_MIPMASK_STEPS)`, load it, and compile its header with `sh4der_mipmask_curve_hdr(&hdr_beam, tex_beam, 64, PVR_FILTER_BILINEAR)`.

### Each frame

5. In the opaque list, draw the ground with u and v that run across the world at a fixed rate.
6. For trilinear filtering, compile a second header with `SH4DER_MIPMASK_TRI_B` and draw the ground a second time in the translucent list. The first pass uses `SH4DER_MIPMASK_TRI_A`.
7. In the translucent list, for each lamp: `sh4der_mipmask_beam(rec, apex, fwd, right, reach, near_w, SH4DER_MIPMASK_SPREAD, argb)`, transform the four records, check both triangles with `sh4der_tri_area_px_ok` and send them as one strip under the beam's header. `argb` is the beam's colour, and its alpha is the beam's strength (DUSK CONVOY uses 0xc8, about 80 %).

### Code sketch

```c
#include "sh4der_mipmask.h"

#define SIDE 256u
static uint16_t ground[(0xAAB0u + 2u * SIDE * SIDE) / 2u] __attribute__((aligned(32)));   /* sh4der_mipmask_bytes(256) / 2 */
static uint16_t slats[64u * 64u] __attribute__((aligned(32)));
static pvr_poly_hdr_t hdr_ground, hdr_beam;

void ground_load(pvr_ptr_t tex, pvr_ptr_t tex_beam) {
    static const uint32_t pick[9] = { 0x23703a, 0x23703a, 0x63b552, 0xb98450, 0xb98450, 0xd8a86c, 0xffa45c, 0xffa45c, 0xffa45c };
    unsigned l;

    for (l = 0; l < sh4der_mipmask_levels(SIDE); l++)             /* level 0 is the full size */
        sh4der_mipmask_fill(ground, SIDE, l, sh4der_mipmask_565(pick[l]));
    pvr_txr_load(ground, tex, sh4der_mipmask_bytes(SIDE));
    sh4der_mipmask_hdr(&hdr_ground, tex, SIDE, SH4DER_MIPMASK_BILINEAR, SH4DER_MIPMASK_BIAS_ONE, 1);

    sh4der_mipmask_curve_table(slats, 64u, SH4DER_MIPMASK_SLAT, SH4DER_MIPMASK_SPREAD, SH4DER_MIPMASK_STEPS);
    pvr_txr_load(slats, tex_beam, sizeof slats);
    sh4der_mipmask_curve_hdr(&hdr_beam, tex_beam, 64u, PVR_FILTER_BILINEAR);
}
```

Real ground wants real pictures at the big levels (grass blades, pebbles), not flat colours; the DUSK CONVOY scene's `ph_mip.h` draws its grass, sand and ripples into each level with an integer hash.

## Settings

| Name | Value | What it does |
|---|---|---|
| `SH4DER_MIPMASK_SIDE_MIN` | `8u` | The smallest texture side the helpers take |
| `SH4DER_MIPMASK_SIDE_MAX` | `1024u` | The largest texture side the helpers take |
| `SH4DER_MIPMASK_BIAS_ONE` | `4u` | The mip bias code for 1.00; 2 is 0.50 (sharper), 8 is 2.00 (blurrier) |
| `SH4DER_MIPMASK_LEN_K` | `27146u` | The chip's sqrt(2) - 1, of 65536, used by the level rule |
| `SH4DER_MIPMASK_CURVE_TEX` | `64u` | The beam table's side |
| `SH4DER_MIPMASK_SPREAD` | `0.45f` | A beam's half width at its reach, over its reach |
| `SH4DER_MIPMASK_STEPS` | `4u` | The beam table's levels above black; 0 for a smooth table |
| `SH4DER_MIPMASK_SLATS` | `5u` | Bars across a slatted beam |
| `SH4DER_MIPMASK_RAYS` | `5u` | Rays in a beam of rays |
| `SH4DER_MIPMASK_RINGS` | `6u` | Bands along a beam of rings |

The filter modes for `sh4der_mipmask_hdr`:

| Mode | What it does |
|---|---|
| `SH4DER_MIPMASK_POINT` | One texel of the picked level: hard bands |
| `SH4DER_MIPMASK_BILINEAR` | Four texels of the picked level: soft within a level, a hard step between levels |
| `SH4DER_MIPMASK_TRI_A`, `SH4DER_MIPMASK_TRI_B` | Trilinear in two passes, opaque then added: each level blends into the next |

## Variants

| Variant | What changes |
|---|---|
| Material horizon | Grass, then sand, then the haze colour: the ground fades into the sky's colour by itself. |
| Level rainbow | Each level a flat colour: shows the PVR's choice of level for every pixel, to tune a bias. |
| Whispering floor | Each level an unrelated picture (a word, a face): each shows only at its own distance. |
| Sharper or blurrier | A bias under 4 pushes every band away from the camera; over 4 pulls them nearer. |
| Beam shapes | Soft, slats, rays or rings, all from the same quad: only the table changes. |

## What each mistake looks like

The DUSK CONVOY scene has a key for the look, the filter, the bias and the beam's shape.

| Mistake | What you see |
|---|---|
| The texture loaded from the full-size level's offset, not its first byte | The ground shows the wrong level's picture, shifted, or garbage at a distance. |
| The texture not twiddled, or not square | The hardware manual allows mip maps only on twiddled squares and does not say what the chip draws otherwise; the helpers refuse such sizes. |
| Every level the same picture scaled down | Ordinary mipmapping: no change of material. |
| Trilinear with only the first pass | The ground looks darker in bands: each pass carries part of the mix. |
| The beam's records sent in loop order, not strip order | A bow tie: two triangles crossed over the lamp. |
| A beam's u and v set from screen places | The shape slides and bends as the camera moves. |
| The beam's header with plain MODULATE instead of MODULATEALPHA | Every beam at full strength: an RGB565 texel has no alpha, so the vertex alpha is ignored. |

## Pitfalls

- **The bands follow the camera, not the ground.** They stay at a fixed distance as the ground slides under them. For ground that must keep a mark in place, use a texture whose levels are ordinary copies.
- **The level is picked per pixel from one value per polygon.** The PVR measures how fast u and v change once per polygon (at the screen's top left corner, not at the pixel) and scales it by the square of each pixel's depth. So on a flat ground with one texture mapping every polygon has the same value, and the bands are lines of equal depth across the screen. Give two neighbouring polygons different mappings (another tiling, a turned texture) and each gets its own value: the bands step where they meet.
- **A render target has no mip levels.** The trick needs a texture loaded at start.
- **Mipmapped textures must be square, twiddled and at least 8 x 8.** The helpers refuse other sizes.
- **The table is clamped, not repeated.** `sh4der_mipmask_curve_hdr` clamps u and v, so the beam's edge does not wrap round to the other side of the table.
- **Turn dithering off only to read the picture back.** On screen the dither does no harm.

## Credits

The rule the expected result uses for the PVR's level per pixel was worked out from skmp's PowerVR2 test programs, which measure it on the chip.

## Related

- [Depth of Field by Mip Bias](dofmip.md): a mip bias per polygon from its depth, for a blur that follows focus.
- [Fake Anisotropic Filtering](fakeaf.md): a mip bias per polygon from its slope to the eye.
- [Light Pools and Blob Shadows](pool.md): headlight wedges and lamp discs on the ground, faded by vertex alpha.
- [Film Negatives: the Picture Inverted by One Polygon's Blend](negative.md): an earlier scene on the same disc.
- [PVR fixed-function hacks research](../research/pvr-fixed-function-hacks.md): tricks 10 and 12, and the scene's recipe.
- [Genre guide: surfaces and materials](../start-here/genre-surfaces-and-materials.md).
