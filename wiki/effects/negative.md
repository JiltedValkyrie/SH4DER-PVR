---
title: "Film Negatives: the Picture Inverted by One Polygon's Blend"
tags: [effect, negative, film-negatives, blend, post, routine]
updated: 2026-12-07
sources: [include/sh4der_negative.h, test/negative_test.c, demo/pvrhacks/ph_neg.h, demo/pvrhacks/ph_s7.c, wiki/reference.md "The negative effect", wiki/research/film-negatives.md]
---
# Film Negatives: the Picture Inverted by One Polygon's Blend

![A harbour seen through a round window that has been turned into a film negative, with an orange sky and a cyan boat](../images/negative.png)

**What you will learn:** how to turn the finished picture, or part of it, into a photographic negative with one translucent polygon, with no read of the frame and no work per pixel on the SH-4; the looks and shapes you can give it; the calls in order; and what goes wrong when a step is off.
**For:** a programmer who wants a flashback, a camera flash's after-image, a hit, a psychic vision or a scanner's view.

> **In plain words.** When the PVR draws a see-through polygon, it mixes the polygon's colour with the colour already on the screen under it. You choose how much of each it keeps, and one of the choices is "1 minus the colour on the screen". A white polygon drawn that way leaves 255 minus each channel: the negative of whatever is under it. A grey polygon with the right second setting goes part way, a pure red one turns only the red channel negative, and an orange one gives the orange look of colour-negative film. The polygon can be any shape: the whole screen, a circle that opens, a wipe, or one object's own polygons drawn a second time. In the FILM NEGATIVES scene of the PVR hacks disc, a harbour at noon turns negative under each of these.

## Try this first

These are the header's defaults (README "Negative tuning"):

| Setting | Value |
|---|---|
| Look | `SH4DER_NEGATIVE_FULL`: white, every channel 255 - d |
| `SH4DER_NEGATIVE_ORANGE` | `0xff994d`, the tint of the mask look |
| `SH4DER_NEGATIVE_IRIS_SIDES` | 32 corners for a round shape |

1. At load, compile the layer's header: `sh4der_negative_hdr(&hdr, 0, PVR_DEPTHCMP_ALWAYS)`.
2. Each frame, in the translucent list after the scene and before the HUD, send that header and a full-screen quad whose vertex colour is `sh4der_negative_argb(SH4DER_NEGATIVE_FULL, 1.0f, 0)`.

Header: [sh4der_negative.h](../../include/sh4der_negative.h). The test program is `test/negative_test.c`, run by `make test`. The client is the FILM NEGATIVES scene of the PVR hacks disc (`demo/pvrhacks/ph_s7.c`, the scene and the check's model in `ph_neg.h`). Guide: [Genre guide: camera and screen](../start-here/genre-camera-and-screen.md).

## What it does

The PVR blends each channel of a translucent polygon's colour c with the colour d under it as c x (source factor) + d x (destination factor). The layer always uses "1 minus the other colour" (1 - d) as the source factor. The looks differ in the polygon's colour and in the destination factor:

| Look | Polygon colour | Destination factor | Result per channel |
|---|---|---|---|
| `SH4DER_NEGATIVE_FULL` | white | zero | 255 - d: a full negative |
| `SH4DER_NEGATIVE_FADE` | grey, level a | 1 minus the polygon's colour | a (1 - d) + (1 - a) d: part way to the negative |
| `SH4DER_NEGATIVE_RED`, `_GREEN`, `_BLUE` | that primary | 1 minus the polygon's colour | that channel inverted, the other two kept |
| `SH4DER_NEGATIVE_MASK` | a tint | zero | tint x (1 - d): colour-negative film |

`sh4der_negative_argb(look, a, tint)` gives the colour and `sh4der_negative_mixes(look)` says which destination factor the look needs (1 for "1 minus the polygon's colour", 0 for zero).

## When to use it

- A flashback, a dream or a vision: the screen fades to its negative and back.
- A camera flash's after-image, or a hit: a short, full negative.
- A scanner, a sonar or a psychic view: an iris or one object inverted while the rest stays as it is.
- A colour-negative film look for a title card or a photo being developed.
- Not for a negative that must survive into the next frame's picture: the layer is drawn every frame.

## How to add it

What you need: the translucent list and one compiled header for each destination factor you use. No video memory and no texture.

### At load

1. `sh4der_negative_hdr(&hdr[0], 0, PVR_DEPTHCMP_ALWAYS)` for the full and mask looks.
2. `sh4der_negative_hdr(&hdr[1], 1, PVR_DEPTHCMP_ALWAYS)` for the fade and one-channel looks.
3. For one object only, the same with `PVR_DEPTHCMP_GEQUAL`.

### Each frame

4. Draw the scene in the opaque list as always.
5. In the translucent list, before the HUD: the header for the look's factor (`hdr[sh4der_negative_mixes(look)]`), then the shape, every vertex coloured `sh4der_negative_argb(look, a, tint)`:
   - the whole screen: one quad;
   - a circle: `sh4der_negative_iris(rec, SH4DER_NEGATIVE_IRIS_SIDES, cx, cy, r, z, argb)`, sent as one strip;
   - a wipe: a quad that grows from one edge;
   - one object: its own polygons sent again, with the same screen positions, under the GEQUAL header. Only the pixels where that object is the nearest thing pass the depth test.
6. Draw the HUD after the layer, so its text stays positive.

### Code sketch

```c
#include "sh4der_negative.h"

static pvr_poly_hdr_t hdr[2];
static sh4der_sqsend_rec_t iris[SH4DER_NEGATIVE_SIDES_MAX] __attribute__((aligned(32)));

void negative_load(void) {
    sh4der_negative_hdr(&hdr[0], 0, PVR_DEPTHCMP_ALWAYS);
    sh4der_negative_hdr(&hdr[1], 1, PVR_DEPTHCMP_ALWAYS);
}

/* inside the translucent list, after the world and before the HUD; open is 0 .. 1 */
void negative_iris(unsigned look, float a, float open) {
    const uint32_t argb = sh4der_negative_argb(look, a, SH4DER_NEGATIVE_ORANGE);
    const unsigned n = sh4der_negative_iris(iris, SH4DER_NEGATIVE_IRIS_SIDES, 320.0f, 240.0f, 12.0f + 400.0f * open, 2.0f, argb);

    if (!n) return;
    pvr_prim(&hdr[sh4der_negative_mixes(look)], sizeof hdr[0]);
    pvr_prim(iris, n * sizeof iris[0]);
}
```

## Settings

| Name | Value | What it does |
|---|---|---|
| `SH4DER_NEGATIVE_ORANGE` | `0xff994d` | Colour-negative film's orange base, (255, 153, 77) |
| `SH4DER_NEGATIVE_CYAN` | `0x4dd9ff` | A cold tint for the mask look, (77, 217, 255) |
| `SH4DER_NEGATIVE_SEPIA` | `0xffd699` | A warm paper tint for the mask look, (255, 214, 153) |
| `SH4DER_NEGATIVE_IRIS_SIDES` | `32u` | The iris's corners |
| `SH4DER_NEGATIVE_SIDES_MAX` | `64u` | `sh4der_negative_iris` refuses more corners than this |

## Variants

| Variant | What changes |
|---|---|
| Fade in and out | The fade look with a running from 0 to 1 and back. |
| One channel | Red, green or blue alone: blue inverted turns white to yellow and a blue sky to green. |
| Colour-negative film | The mask look with the orange tint; cyan or sepia for a cold or a warm print. |
| Iris | A circle from the middle that opens and closes. |
| Wipe | A quad that grows from the bottom of the screen. |
| One object | The object's polygons sent again under the GEQUAL header: the sea inverts, the boats in front of it do not. |

## What each mistake looks like

The FILM NEGATIVES scene has a key for each look and shape.

| Mistake | What you see |
|---|---|
| The fade look with the zero factor | A dark negative, never the picture: the grey only scales 1 - d. |
| The layer drawn after the HUD | The HUD's text turns negative too. |
| One object sent again with depth compare always | The object's whole shape inverts, even where something in front of it covers it. |
| A full-screen flip faster than three times a second | A strobe. Keep a full-screen flip under three per second. |

## Pitfalls

- **At half way every pixel is grey.** With the fade at 0.5, every channel comes out as 127 or 128 whatever is under it, so the picture vanishes for that moment. Pass through the middle quickly.
- **Only the blend makes a negative.** Reading the frame in another texture format, or changing the display's settings, moves bits and flips none. The blend works on the chip's 8-bit colours before the frame is packed into 16 bits, and a full negative packs to exactly the negative of the 16-bit picture.
- **KallistiOS's name for the destination factor.** As a destination factor, the code `PVR_BLEND_INVDESTCOLOR` means 1 minus the polygon's own colour. `sh4der_negative_hdr` sets it for you.
- **Sorted translucent polygons.** With autosort on, the layer's depth decides its place among the translucent polygons. Give it a depth nearer than the world's see-through polygons you want inverted, and farther than the HUD.
- **Turn dithering off only to read the picture back.** On screen the dither does no harm.

## Related

- [Film Grain and Wear](film.md): flicker, scratches and dust that pair with a negative for an old-film look.
- [Vignette, Film Grain and Flash](lens.md): the full-screen flash that can come before a negative.
- [Light Rings: Waves Moved by One Number per Polygon](ripple.md): the scene before it on the same disc.
- [Film negatives research](../research/film-negatives.md): the research page this effect comes from.
- [Genre guide: camera and screen](../start-here/genre-camera-and-screen.md).
