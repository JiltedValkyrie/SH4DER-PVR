---
title: "Light Rings: Waves Moved by One Number per Polygon"
tags: [effect, ripple, light-rings, bump, texture, routine]
updated: 2026-12-07
sources: [include/sh4der_ripple.h, test/ripple_test.c, demo/pvrhacks/ph_rain.h, demo/pvrhacks/ph_s6.c, wiki/reference.md "The ripple effect", wiki/research/pvr-fixed-function-hacks.md]
---
# Light Rings: Waves Moved by One Number per Polygon

![Rings of light spreading across a frozen pond, with pine trees on the far shore](../images/ripple.png)

**What you will learn:** how to make rings of light run across a surface (ripples, scan rings, a turning spiral) from one texture you make once, with no texture written each frame and no work per pixel on the SH-4; the calls in order; and what goes wrong when a step is off.
**For:** a programmer who wants rain rings on a pond, a sonar ping, a shockwave on the ground or a hypnotic floor.

> **In plain words.** Make a texture that stores, for each texel, where it sits in a wave: for rings, its distance from the middle. Each frame, give the PVR one number, Q. The PVR lights each pixel by how close the texel's place in the wave is to Q, as a smooth cosine: bright where they match, dark half a wave away. So the bright rings sit where the distance equals Q, and as Q grows they move outward. The texture never changes; only the number does. The PVR part that does this is its bump unit, which normally lights bumpy surfaces from a stored direction; here the "direction" is the place in the wave, and the "light" is Q. Q is one number per polygon, so every set of rings can be at its own age. In the LIGHT RINGS scene of the PVR hacks disc, rain falls on a frozen pond and every drop leaves a set of rings that runs out and fades.

## Try this first

These are the header's defaults (README "Ripple tuning"):

| Setting | Value |
|---|---|
| `SH4DER_RIPPLE_TEX` | A 128 x 128 pattern texture, twiddled |
| `SH4DER_RIPPLE_WAVE` | 16 texels from one crest to the next |
| `SH4DER_RIPPLE_CONTRAST` | 0.5: the level runs from 0 in a trough to 1 on a crest |
| `SH4DER_RIPPLE_SECTORS`, `_BANDS` | A disc of 16 cells round it by 6 out from the middle |
| `SH4DER_RIPPLE_WIDTH` | 0.25: the travelling band is a quarter of the disc's radius wide |

1. At load, make the rings texture with `sh4der_ripple_texels(texels, 128, SH4DER_RIPPLE_CIRCLES, SH4DER_RIPPLE_WAVE)`, load it with `pvr_txr_load` as it is (it is twiddled already), and compile `sh4der_ripple_hdr`.
2. Each frame, for each set of rings: its word from its age, then its disc, then each cell sent as one strip.

Header: [sh4der_ripple.h](../../include/sh4der_ripple.h). The test program is `test/ripple_test.c`, run by `make test`. The client is the LIGHT RINGS scene of the PVR hacks disc (`demo/pvrhacks/ph_s6.c`, the scene's model in `ph_rain.h`). Guide: [Genre guide: water and weather](../start-here/genre-water-and-weather.md).

## What it does

| Step | Who does it | What happens |
|---|---|---|
| 1. The pattern (once) | SH-4, at load | Each texel's two bytes: its place in the wave (0 to 255 a wave) and how strong the wave is there (an elevation: 0 full, 255 none). |
| 2. The word | SH-4, per set of rings, each frame | K1 = 255 (1 - h), K2 = 0, K3 = 255 - K1, and Q from the age and the speed, packed in the offset colour. |
| 3. The disc | SH-4, per set of rings, each frame | 7 rings of 17 vertices: the texture across the disc, the word in every vertex, the vertex alpha a band that travels out and fades. |
| 4. The waves | PVR | Each pixel's level is K1 + K3 cos S cos(R - Q): the texel's alpha, with its colour white. |
| 5. The add | PVR | The level times the vertex colour times the vertex alpha, added to the picture. |

## When to use it

- Rain on water or ice, a stone dropped in a pond, a splash that spreads.
- A sonar ping or a scan ring sweeping a floor, a shockwave on the ground.
- A hypnotic floor: a turning spiral, bars that scroll, two sets of rings that make still lines where they cancel.
- Not for a wave that must bend round obstacles or reflect off walls: the pattern is fixed and only moves along itself.

## How to add it

What you need: one translucent list, the pattern texture in video memory (32 KB at 128 x 128), and a way to transform and send records (the store-queue sender, or `pvr_prim`).

### At load

1. `sh4der_ripple_texels(texels, 128, pattern, wave)` into a 32-byte aligned `uint16_t` array.
2. `pvr_txr_load(texels, tex, sizeof texels)`: the array is twiddled already.
3. `sh4der_ripple_hdr(&hdr, tex, 128, PVR_FILTER_BILINEAR)`.

### Each frame, per set of rings

4. `word = sh4der_ripple_word(h, sh4der_ripple_q(age, speed))`: speed in waves per second, below 0 for inward.
5. `sh4der_ripple_disc(rec, centre, au, av, front, width, fade, rgb, word)`: the disc lies across the axes `au` and `av` (each the radius long); `front` is how far the band has gone (0 the middle, 1 the rim), `fade` its strength.
6. Transform the records to the screen.
7. For each cell, `sh4der_ripple_cell(j, k, idx)` gives its 3 or 4 corners in loop order; send them as one strip after the header. A cell whose corners all have alpha 0 adds nothing: skip it.

### Code sketch

```c
#include "sh4der_ripple.h"

static uint16_t texels[128 * 128] __attribute__((aligned(32)));
static sh4der_sqsend_rec_t rec[SH4DER_RIPPLE_VERTS] __attribute__((aligned(32)));

void rings_load(pvr_ptr_t tex, pvr_poly_hdr_t *hdr) {
    sh4der_ripple_texels(texels, 128, SH4DER_RIPPLE_CIRCLES, SH4DER_RIPPLE_WAVE);
    pvr_txr_load(texels, tex, sizeof texels);
    sh4der_ripple_hdr(hdr, tex, 128, PVR_FILTER_BILINEAR);
}

/* a set of rings `age` seconds old, lasting `life`, on the ground at (x, z), radius r */
void rings_build(float x, float z, float r, float age, float life) {
    const float c[3] = { x, 0.01f, z }, au[3] = { r, 0.0f, 0.0f }, av[3] = { 0.0f, 0.0f, -r };
    const float f = 1.0f - age / life;
    const uint32_t word = sh4der_ripple_word(SH4DER_RIPPLE_CONTRAST, sh4der_ripple_q(age, 3.0f));

    sh4der_ripple_disc(rec, c, au, av, age / life, SH4DER_RIPPLE_WIDTH, f * (2.0f - f), 0xa8ecffu, word);
    /* transform rec to the screen, then send each cell from sh4der_ripple_cell as one strip after the header */
}
```

## Settings

| Name | Value | What it does |
|---|---|---|
| `SH4DER_RIPPLE_TEX` | `128u` | The pattern texture's side in texels (a power of two) |
| `SH4DER_RIPPLE_WAVE` | `16.0f` | Texels from one crest to the next |
| `SH4DER_RIPPLE_CONTRAST` | `0.5f` | h: 0 flat, 0.5 a full wave from 0 to 1, 1 hard bands with black troughs |
| `SH4DER_RIPPLE_ARMS` | `3u` | The spiral's arms |
| `SH4DER_RIPPLE_SECTORS` | `16u` | A disc's cells round it |
| `SH4DER_RIPPLE_BANDS` | `6u` | A disc's cells from the middle out |
| `SH4DER_RIPPLE_WIDTH` | `0.25f` | The travelling band's width, as a share of the disc's radius |

The patterns `sh4der_ripple_texels` makes:

| Pattern | What it looks like |
|---|---|
| `SH4DER_RIPPLE_CIRCLES` | Rings round the middle that run out as Q grows |
| `SH4DER_RIPPLE_SPIRAL` | The angle added to the distance: a spiral with `SH4DER_RIPPLE_ARMS` arms that turns |
| `SH4DER_RIPPLE_STRIPES` | Straight bars that scroll and tile |
| `SH4DER_RIPPLE_TWO` | Two sets of rings added: still lines where they cancel. The strength of the sum goes in the elevation byte |

## Variants

| Variant | What changes |
|---|---|
| Inward | A negative speed: the rings run back toward the middle. |
| Standing | Speed 0: the waves stand still and only the band the SH-4 sets moves. |
| No band | Width 0: the whole disc shows the waves, fading as one. |
| A tiled floor | The stripes on a large quad with the texture repeated: a sea of moving glints. |
| Point sampled, short wave | A wave every 2 or 3 texels, point sampled: the waves alias into a shimmering moire. A deliberate glitch. |

## What each mistake looks like

The LIGHT RINGS scene has a key for each of these.

| Mistake | What you see |
|---|---|
| The speed's sign wrong | Rings run inward, back into the drop. |
| Contrast near 1 | Hard bands, black between them. |
| Contrast near 0 | A faint shimmer with no rings. |
| A short wave, point sampled | Moire: the rings break into flickering patches. |
| Different words in one disc's vertices | The rings jump: the PVR takes Q from one vertex, not a blend. |

## Pitfalls

- **Keep the texture twiddled.** A bump texture that is not twiddled, filtered bilinear, hangs the render. Never draw a render target as this texture with the filter on.
- **The level is close to a cosine, not equal to it.** The console's curve sits a few codes off a true cosine, most on the steep parts. Allow a few codes when you check a read-back against the model.
- **Q is one number per polygon.** Give every vertex of a disc the same word.
- **The direction byte wraps.** A wave every 16 texels on a 128 texture tiles; the stripes tile only when the side is a whole number of waves.
- **Turn dithering off while the check's target is read back.** Only the read-back needs it.

## Related

- [Metaballs: Blobs Joined by an Alpha Threshold](blobs.md): the scene before it on the same disc.
- [PVR lighting: a model's faces lit without the SH-4](bumplit.md): the same unit used for real light.
- [Rain Splashes](splash.md) and [Puddles](puddle.md): rain effects these rings can sit under.
- [PVR fixed-function hacks](../research/pvr-fixed-function-hacks.md): the research page this trick comes from.
- [Genre guide: water and weather](../start-here/genre-water-and-weather.md).
