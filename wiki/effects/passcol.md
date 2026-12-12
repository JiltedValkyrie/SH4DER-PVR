---
title: "Pass colours"
tags: [helper, passcol, debugging, pass-colours, read-back, core]
updated: 2026-12-07
sources: [include/sh4der_passcol.h, test/passcol_test.c, wiki/reference.md "The passcol helper", wiki/research/film-negatives.md]
---
# Pass colours

**What you will learn:** how to switch a game into a debugging view where every draw shows as one flat colour of its own, how to read that view by eye and from a picture read back from the chip, and what can spoil the colours.
**For:** a programmer whose frame has several passes or many objects and who wants to see which draw made a pixel, which pass never drew, where two pieces leave a gap, or how many see-through layers pile up in one place.

> **In plain words.** You give each draw in your frame a small number: the sky 1, the ground 2, the houses 3, and so on. While the view is on, each tagged draw is sent with no texture, no fog and no blending, in a flat colour made from its number. The frame turns into solid blocks: red sky, green ground, yellow houses. A pass that never drew leaves its colour missing, a gap shows as black, and a draw in the wrong order covers what it should not. The colours are chosen so that the 16-bit pixel the chip writes spells the number back exactly, so a program can read a pixel and know which draw won it. A second view counts layers instead: each draw adds one step of grey, so the brightest places are where the chip blends the most see-through polygons. This is a debugging view, not an effect: switch it on with a button while you work and leave it out of a build for players.

## Try this first

These are the header's defaults (README "Passcol tuning"):

| Setting | Value |
|---|---|
| `SH4DER_PASSCOL_ENABLE` | `1`: the view can be switched on at run time |
| `SH4DER_PASSCOL_LAYER_STEP` | `16u`: each layer adds 16 to red, green and blue in the layer view |
| `SH4DER_PASSCOL_ID_MAX` | `65534u`: the largest tag |

1. Number your passes 1, 2, 3 and so on, in the order they are drawn.
2. Keep a `unsigned view` in the game, `SH4DER_PASSCOL_OFF` at start, and step it on a button: off, IDs, layers.
3. Each time it changes, between frames, call `sh4der_passcol_screen(view, dither, r, g, b)` with your own dithering (1 or 0) and cleared colour.
4. Send each draw's header through `sh4der_passcol_header` and its vertices through `sh4der_passcol_recs`, with the draw's number.

Header: [sh4der_passcol.h](../../include/sh4der_passcol.h). The test program is `test/passcol_test.c`, run by `make test`. Guide: [Genre guide: tools and safety](../start-here/genre-tools-and-safety.md).

## What you see

### The ID view

Each tagged draw is one flat colour. The number's bits are dealt out to the top bits of red, green and blue in turn, so the first numbers are the most different colours:

| Tag | Colour |
|---|---|
| 1 | red |
| 2 | green |
| 3 | yellow |
| 4 | blue |
| 5 | magenta |
| 6 | cyan |
| 7 | grey |
| 8 to 15 | 0 to 7 again with a quarter of red added (8 is a dark red) |
| 0 | not tagged: the draw keeps its own colours |
| nothing drawn | black |
| a tag over 65,534 | white, the same as text over the view |

The first seven are half bright, not full: each channel is the top bit of its field. Higher numbers mix in the lower bits, so tags far apart can look alike on screen even though they read back apart. Keep the tags you want to see by eye under 64.

Where draws overlap, the one in front wins, exactly as in the normal picture: the opaque list keeps the nearest, and the translucent list keeps the one its sort draws last.

### The layer view

Each tagged draw is a grey of `SH4DER_PASSCOL_LAYER_STEP` in each channel. A polygon in the opaque list replaces what is under it, so the opaque scene shows as one step wherever it covers: the chip only shades the frontmost opaque pixel, so that is the true count. Each translucent draw adds another step. With the default of 16, a pixel can count up to `SH4DER_PASSCOL_LAYERS_MAX` (15) layers before it turns white; 15 means "15 or more".

## How to turn it on in a game

What you need: each draw's polygon context (`pvr_poly_cxt_t`) kept from load, beside its compiled header; one spare header; and, for vertex records you keep from frame to frame, a copy to send.

### At load

1. Fill each draw's context as you already do, keep it, and compile your own header from it.
2. Give each draw a tag. Use an `enum` so the numbers stay the same from build to build.

### When the view changes

3. Between frames, with no render running: `sh4der_passcol_screen(view, dither, r, g, b)`. With the view on it turns the dither off and makes the cleared colour black, so an empty pixel reads as nothing. With the view off it puts back the dithering and the cleared colour you give it.

### Each frame, for each draw

4. `h = sh4der_passcol_header(view, &cxt, &own, &spare, &form)`. With the view off it returns your own header at the cost of one compare. With the view on it copies your context; turns off fog, Gouraud shading, the blend, and the texture and offset colour (a punch-through draw keeps both, see "Textured draws"); compiles it into the spare header and returns that. `form` tells the vertices how to carry the colour.
5. Send `h` with `pvr_prim`. `pvr_prim` copies the header, so one spare header serves every draw.
6. When `form` is not 0, write the tag's colour into a copy of the vertices: `sh4der_passcol_recs(view, form, tag, copy, n)`. For vertices you build fresh every frame, call it on them directly. The records are `sh4der_sqsend_rec_t`, the same layout as KallistiOS's `pvr_vertex_t`. In your own vertex loop, `sh4der_passcol_vertex(view, form, tag, &argb, &oargb)` does one vertex.
7. Send the vertices as you always do.

### Code sketch

```c
#include <string.h>
#include "sh4der_passcol.h"

enum { TAG_SKY = 1, TAG_GROUND, TAG_HOUSES, TAG_PEOPLE, TAG_GLASS };   /* red, green, yellow, blue, magenta */

static unsigned view = SH4DER_PASSCOL_OFF;
static pvr_poly_hdr_t spare;
static sh4der_sqsend_rec_t copy[512] __attribute__((aligned(32)));

/* the debug button, between frames */
void passcol_next(void) {
    view = (view + 1u) % SH4DER_PASSCOL_VIEWS;
    sh4der_passcol_screen(view, 1, 0.40f, 0.62f, 0.90f);   /* the game's own dithering and sky colour, given back when off */
}

/* one draw: its kept context and header, its records, its tag */
void draw_tagged(const pvr_poly_cxt_t *cxt, const pvr_poly_hdr_t *own, const sh4der_sqsend_rec_t *v, unsigned n, unsigned tag) {
    unsigned form;
    const pvr_poly_hdr_t *h = sh4der_passcol_header(view, cxt, own, &spare, &form);

    pvr_prim(h, sizeof *h);
    if (!form) {                                        /* the view is off, or the draw is left as it is */
        pvr_prim(v, n * sizeof v[0]);
        return;
    }
    while (n) {                                         /* the TA takes vertices as a stream, so 512 at a time is fine */
        const unsigned k = n < 512u ? n : 512u;

        memcpy(copy, v, k * sizeof v[0]);
        sh4der_passcol_recs(view, form, tag, copy, k);
        pvr_prim(copy, k * sizeof copy[0]);
        v += k;
        n -= k;
    }
}
```

## How to read it

**By eye.** Look for a colour that should be there and is not (a pass that never drew), black where something should be (a gap, or a draw culled away), or a colour on top that should be underneath (a draw in the wrong order or with the wrong depth test). In the layer view, look for white: the places where too many see-through polygons stack.

**From a picture read back.** Wait for the render to finish (`sh4der_pvrx_wait_idle`), then read the frame or a render target into RAM. The fast way for a render target is a DMA copy (`sh4der_pvrx_vram_download`). Then:

| Call | What it gives |
|---|---|
| `sh4der_passcol_id_of(px)` | the tag that won a 16-bit RGB565 pixel; 0 for nothing drawn, 65,535 for white text or a refused tag |
| `sh4der_passcol_id_of_rgb(rgb)` | the same from a 24 or 32-bit pixel |
| `sh4der_passcol_layers_of(px)` | the layer view's count at a pixel |
| `sh4der_passcol_census(px, w, h, stride, &c)` | a legend: up to `SH4DER_PASSCOL_LEGEND_MAX` (16) tags, most pixels first, with each one's colour and pixel count; also the pixels of nothing, of white and of tags past the 16th |
| `sh4der_passcol_row_text(&c.row[k], text)` | one legend line, `ID    12    3104 px`, to draw beside a swatch of `c.row[k].argb` |
| `sh4der_passcol_colour(tag)` | the colour a tag is drawn in, for a swatch or a key on screen |

A check in a test program can draw the scene in the ID view, read it back, and compare every pixel's tag with the one it expects. The colours sit in the middle of each 565 step, so a drift inside the chip of one level in green, or up to three in red and blue, still reads back as the same tag.

## How many tags fit

A pixel of the frame is one 16-bit RGB565 word, so it can hold 65,536 different values. Two are kept: 0 (black) is the cleared colour, "nothing drawn", and 65,535 (white) is for text and markers you draw over the view. That leaves 65,534 tags, 1 to `SH4DER_PASSCOL_ID_MAX`. `sh4der_passcol_tag_ok(tag)` says whether a number is one. A tag of 0 means "not tagged" and leaves the draw as it is. A tag over the limit is drawn white, so it can never be read back as another draw.

## Textured draws

A texture multiplies the vertex colour, which would change the tag, so the header drops the texture (`SH4DER_PASSCOL_FLAT`): the polygon shows its whole outline in the tag's colour. Holes made by a texture's alpha (a fence, a leaf) are filled in.

A punch-through polygon is the exception (`SH4DER_PASSCOL_SHAPE`). Its shape comes from its texture's alpha, so the header keeps the texture and its alpha test. The vertex colour becomes black, which the texture multiplies to nothing, and the tag's colour goes in the offset colour, which the chip adds after the texture. The leaf keeps its outline and is filled with the tag's colour. Read a few pixels back the first time you use this form, to check the add is exact on your setup.

A punch-through draw with 16-bit texture coordinates is drawn flat instead. Its vertices hold their colours one word earlier than the 32-byte record type, so the offset colour would land in the wrong place.

## Settings

| Name | Value | What it does |
|---|---|---|
| `SH4DER_PASSCOL_ENABLE` | `1` | 0 compiles the view out: every call returns its input with no compare |
| `SH4DER_PASSCOL_LAYER_STEP` | `16u` | Grey added per layer in the layer view: 8, 16 or 32 (count up to 31, 15 or 7) |
| `SH4DER_PASSCOL_ID_MAX` | `65534u` | The largest tag: a 565 word less black and white |
| `SH4DER_PASSCOL_LEGEND_MAX` | `16u` | Rows a census can hold |
| `SH4DER_PASSCOL_TEXT` | `20u` | Bytes of a legend line, the end included |

## Variants

| Variant | What changes |
|---|---|
| One tag per pass | The plain use: a handful of numbers, each a bright colour. |
| One tag per object | Every object its own number: a read-back pixel names the object, as a picking buffer does. Neighbouring numbers may look alike; the read-back still tells them apart. |
| Several renders in one frame | A render target pass and then the screen: give each render's draws their own range of tags (1 to 99 for the reflection, 100 and up for the screen) and read each one back on its own. |
| The layer view | The same tags, a grey per layer: where the translucent list costs the most. |
| A build for players | `-DSH4DER_PASSCOL_ENABLE=0`: the calls stay in the code and do nothing. |

## What each mistake looks like

| Mistake | What you see |
|---|---|
| The dither left on | On screen the blocks look speckled; read back, scattered pixels in a block give other tags. |
| The cleared colour not black | Empty pixels read back as some tag instead of 0. |
| A draw sent with its own header and the tag's vertex colours | The texture or the blend still shows through, and the read-back gives a nearby or random tag. |
| A tagged form used with the wrong header | `SH4DER_PASSCOL_SHAPE` vertices under a header with no texture: the draw comes out black. |
| Kept records written in place | After the view is turned off, that draw stays in its flat colour: its real colours were overwritten. |
| An untagged draw in the view | It keeps its own colours, which read back as tags that do not exist. |

## Pitfalls

- **Dithering.** With the dither on, the chip adds a small pattern to each channel before it cuts it to 5 or 6 bits, which can push a pixel into the next step and so to another tag. `sh4der_passcol_screen` turns it off for the view, and puts back the setting you pass when the view goes off. KallistiOS starts with the dither on, so pass 1 unless your game turns it off.
- **Blending.** A translucent polygon mixed with what is under it is a new colour and a wrong tag. The view's header sets the blend to "this polygon only" (source ONE, destination ZERO), so do not send a tagged draw with its own header.
- **Fog.** Fog mixes the fog colour in by depth. The view's header turns fog off; a fog colour or table you change during the frame does not matter while it is off.
- **Texture modulation and the offset colour.** A texture times the vertex colour, or an offset colour added on top, changes the tag. The view's header turns both off, except for punch-through polygons, which use them on purpose (see "Textured draws").
- **Modifier volumes, float and intensity colours.** A cheap-shadow modifier volume (one colour darkened inside the volume) would darken the tag, so the view's header switches it off for the draw. A modifier volume in its two-parameter mode gives each vertex two colour sets, and a context with colours sent as floats or as intensities has no packed colour word to write. The header leaves those draws as they are (`form` 0) rather than send a vertex the chip would read wrongly, so they show their own colours.
- **The picture's format.** Read back a 565 picture. A 1555 or 4444 render target, or a display set to 555, drops bits, and different tags read back the same.
- **Text over the view.** Draw it in white, the kept value 65,535, so it never reads as a tag. Coloured text reads as tags that do not exist.
- **The translucent sort.** With autosort on, the translucent list keeps the nearest polygon in front, as in the normal picture. With autosort off, the one sent last wins.

## Related

- [Film negatives research](../research/film-negatives.md): the research page this helper's design comes from.
- [Voronoi Cells from the Depth Test](cells.md): a check that gives each cell a flat colour from its number and reads it back.
- [Film Negatives: the Picture Inverted by One Polygon's Blend](negative.md): the frame's 565 pack with the dither off, used the same way.
- [PVR Extensions](pvrx.md): the wait for the render and the DMA read-back.
- [Genre guide: tools and safety](../start-here/genre-tools-and-safety.md).
