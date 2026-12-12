---
title: "Modifier Volumes: Closed Shapes That Mark the Pixels Inside Them"
tags: [effect, modbox, modifier-volumes, shadow-puppets, mask, routine]
updated: 2026-12-07
sources: [include/sh4der_modbox.h, test/modbox_test.c, demo/pvrhacks/ph_box.h, demo/pvrhacks/ph_s11.c, wiki/reference.md "The modbox effect", wiki/research/pvr-fixed-function-hacks.md]
---
# Modifier Volumes: Closed Shapes That Mark the Pixels Inside Them

**What you will learn:** how to mark every pixel whose surface lies inside a closed convex shape, with the PVR doing the test for each pixel and drawing nothing for the shape; how to turn that mark into a shadow that wraps over steps and edges; the calls in order; and what goes wrong when a step is off.
**For:** a programmer who wants a shadow puppet, a cloud's shadow over uneven ground, or a shape that shows a second look of the surfaces behind it.

> **In plain words.** The PVR keeps one yes-or-no flag for each pixel of the opaque picture. You send it a closed shape (a modifier volume) made of triangles, in a list of its own. For each pixel the chip counts how many of the shape's triangles lie in front of the nearest solid surface there. An odd count means that surface is inside the shape, and the flag is set. The shape itself is never drawn, so it costs no fill. Surfaces compiled with the modifier bit then draw darker wherever the flag is set. Push a flat puppet's outline along the light into a prism that reaches under the floor, and its shadow lands exactly on every step, wall and kerb the prism passes through. In the SHADOW PUPPETS scene of the PVR hacks disc, a hen, a hand and a paper dart throw their shadows over a street of blocks at dusk.

## Try this first

These are the header's defaults (README "Modbox tuning"):

| Setting | Value |
|---|---|
| Kind | `SH4DER_MODBOX_INCLUDE`: the flag is set where the surface is inside |
| `SH4DER_MODBOX_SCALE` | `0.5f`: a marked surface keeps half its colour |
| `SH4DER_MODBOX_LIFT` | `0.05f`: the prism's top sits this far from the puppet, along the light |
| `SH4DER_MODBOX_NEAR` | `0.3f`: every corner must lie beyond this depth |

1. At load, give the opaque modifier list bins in `pvr_init` (`opb_sizes[1] = PVR_BINSIZE_16`), compile one inclusion pair of volume headers with `sh4der_modbox_hdrs(&first, &last, SH4DER_MODBOX_INCLUDE)`, compile the ground's header from a context passed through `sh4der_modbox_receiver`, and set the scale once with `pvr_set_shadow_scale(1, SH4DER_MODBOX_SCALE)` before the first render.
2. Each frame, draw the ground in the opaque list, then open `PVR_LIST_OP_MOD`, send one box made with `sh4der_modbox_box` and projected with `sh4der_modbox_project`, and close the list. The ground inside the box turns darker.

Header: [sh4der_modbox.h](../../include/sh4der_modbox.h). The test program is `test/modbox_test.c`, run by `make test`. The client is the SHADOW PUPPETS scene of the PVR hacks disc (`demo/pvrhacks/ph_s11.c`, the street and the check's expected result in `ph_box.h`). Guide: [Genre guide: light and glow](../start-here/genre-light-and-glow.md).

## What it does

A volume combines with the flag in one of two ways, chosen by the header of its last triangle:

| Kind | Header of the last triangle | What happens to the flag |
|---|---|---|
| `SH4DER_MODBOX_INCLUDE` | `PVR_MODIFIER_INCLUDE_LAST_POLY` | Set where the surface is inside the volume; kept everywhere else |
| `SH4DER_MODBOX_EXCLUDE` | `PVR_MODIFIER_EXCLUDE_LAST_POLY` | Not settled: see "Exclusion volumes" below |

A receiver is an opaque polygon compiled with the modifier bit on. In the cheap shadow mode, which is what `sh4der_modbox_receiver` sets, the polygon has one set of colours, and where the flag is set the chip multiplies them by one scale. That scale is one value for the whole screen (`pvr_set_shadow_scale`), read while the render draws.

A prism (`sh4der_modbox_t`) is a closed convex shape of up to `SH4DER_MODBOX_SIDES_MAX` base corners: a top cap, a bottom cap and one face per side, `4 n - 4` triangles in all. You can build it three ways:

| Call | What it builds |
|---|---|
| `sh4der_modbox_box(m, lo, hi)` | An upright box between two corners |
| `sh4der_modbox_extrude(m, poly, n, dir, lift, floor_y)` | A flat convex outline pushed along a light down to a floor height: a shadow |
| `sh4der_modbox_prism(m, top, bottom, n)` | Any prism from its two caps |

## When to use it

- A shadow puppet, a bird or a plane flying over steps, walls and kerbs: the shadow bends over every edge with no work per pixel.
- A cloud's shadow drifting over a town.
- A window or a beam that shows the surfaces behind it in a second look.
- Not for a shadow that needs soft edges: the flag is on or off.
- Not in the translucent list: keep every volume in the opaque modifier list.

## How to add it

What you need: bins for the opaque modifier list, two volume headers for each kind you use, one receiver header for each surface kind, and the frame's view as eye, target and focal length. No video memory and no texture.

### At load

1. Initialise the PVR with bins for the opaque modifier list. KallistiOS's `pvr_init_defaults` gives that list none, and volumes sent to it are lost:

   ```c
   pvr_init_params_t p = pvr_default_params;    /* KallistiOS's defaults */

   p.opb_sizes[1] = PVR_BINSIZE_16;             /* bins for the opaque modifier list */
   pvr_init(&p);
   ```

2. `sh4der_modbox_hdrs(&first, &last, SH4DER_MODBOX_INCLUDE)` for the volume headers, both checked with `sh4der_poly_hdr_ok` inside the send.
3. For each surface that should darken: fill a `pvr_poly_cxt_t` for the opaque list as always, call `sh4der_modbox_receiver(&cxt)`, then `pvr_poly_compile`.

### Each frame

4. Set the scale once, only when it changes: `pvr_set_shadow_scale(1, scale)`. Wait for the last render to finish before you change it, because the chip reads it while it draws.
5. Make the view with `sh4der_modbox_view(&view, eye, target, focal, cx, cy, SH4DER_MODBOX_NEAR)`.
6. Build each prism in world space, then `sh4der_modbox_project(&view, &m, scr, vw)`. A 0 means a corner does not lie beyond the near plane: leave that prism out whole.
7. Draw the opaque list: the receivers, and any surface that should never darken compiled without the bit.
8. Open `PVR_LIST_OP_MOD`, call `sh4der_modbox_send(&m, scr, vw, SH4DER_MODBOX_NEAR, &first, &last)` for each prism, and close the list.

### Code sketch

```c
#include "sh4der_modbox.h"

static pvr_mod_hdr_t first, last;

void puppet_load(void) {
    sh4der_modbox_hdrs(&first, &last, SH4DER_MODBOX_INCLUDE);
}

/* after the opaque list is closed: every puppet's shadow in one opaque modifier list. Each card is a flat convex
   outline of card_n[i] corners in world space; light is the way the light travels */
void puppet_shadows(const sh4der_modbox_view_t *view, const float (*const *card)[3], const unsigned *card_n, unsigned cards,
                    const float light[3]) {
    float scr[SH4DER_MODBOX_CORNERS_MAX][3], vw[SH4DER_MODBOX_CORNERS_MAX][3];
    sh4der_modbox_t m;
    unsigned i;

    pvr_list_begin(PVR_LIST_OP_MOD);
    for (i = 0; i < cards; i++) {
        if (!sh4der_modbox_extrude(&m, card[i], card_n[i], light, SH4DER_MODBOX_LIFT, -0.3f)) continue;
        if (!sh4der_modbox_project(view, &m, scr, vw)) continue;
        sh4der_modbox_send(&m, scr, vw, SH4DER_MODBOX_NEAR, &first, &last);
    }
    pvr_list_finish();
}
```

The floor height of -0.3 puts each prism's bottom cap under the ground, so the ground lies inside it and is marked. Open the list once per frame and send every prism inside it: KallistiOS takes each list once per scene.

## Settings

| Name | Value | What it does |
|---|---|---|
| `SH4DER_MODBOX_SCALE` | `0.5f` | The cheap shadow's scale: a marked surface's colour times this |
| `SH4DER_MODBOX_LIFT` | `0.05f` | World units the top cap sits off a puppet, along the light, so the puppet itself is not marked |
| `SH4DER_MODBOX_NEAR` | `0.3f` | World units: every corner of a prism must lie beyond this depth |
| `SH4DER_MODBOX_SIDES_MAX` | `8u` | A prism's base corners at most |
| `SH4DER_MODBOX_CORNERS_MAX` | `16u` | Twice the base corners: the size of the `scr` and `vw` arrays |
| `SH4DER_MODBOX_TRIS_MAX` | `28u` | A prism's triangles at most |

## Variants

| Variant | What changes |
|---|---|
| Shadow puppets | Each puppet's flat pieces pushed along the light with `sh4der_modbox_extrude`, sent as inclusion volumes. |
| Cut-out light | One big inclusion box darkens the whole street, then each puppet's prism is sent as an exclusion volume. What shows depends on the exclusion reading. |
| Box test | One inclusion box and one exclusion box that slides through it, over the floor and the blocks. |
| Glass view | The prisms drawn again as faint see-through glass in the translucent list, so you can see the shapes doing the marking. |

## Exclusion volumes

The hardware manual's words say an exclusion volume makes its inside area 0: the flag is cleared inside it (`SH4DER_MODBOX_WORDS`). The formula on the same page, and a model of the chip, say the flag becomes "flag AND inside" for every pixel the volume covers on the screen, and pixels it never covers keep their flag (`SH4DER_MODBOX_FORMULA`). Inside the volume's screen outline the two give opposite answers. Two other readings are possible: the volume changes nothing (`SH4DER_MODBOX_IGNORED`), or it acts as an inclusion one (`SH4DER_MODBOX_UNION`).

The SHADOW PUPPETS scene settles it on a console. It renders a floor, an inclusion box and an exclusion box into a 256 x 256 texture, reads it back, and counts for each reading how many pixels differ from the expected result worked out on the SH-4 with `sh4der_modbox_sample` and `sh4der_modbox_apply`. Until that has run, do not build anything on what an exclusion volume does.

## What each mistake looks like

The SHADOW PUPPETS scene has a key for each mode and for the glass view.

| Mistake | What you see |
|---|---|
| No bins for the opaque modifier list | No shadow at all; the scene's dials line says "no bins for the opaque modifier list". |
| The receiver compiled without `sh4der_modbox_receiver` | That surface never darkens, while the others do. |
| A prism's bottom cap above the floor | The shadow stops at the cap's height: the floor under a puppet stays lit, and only the tops of tall blocks are marked. |
| Part of a prism sent, or a prism cut by the near plane | Pixels the shape never reached are marked, often as a dark wedge across the screen. |
| The scale changed while a render draws | Part of one frame can darken with the old scale and part with the new one. |
| A face turned away from the light compiled as a receiver | It is lit where it should be in its own shade. Give such faces the darkened colour yourself, with no modifier bit. |

## Pitfalls

- **Only opaque surfaces are marked.** The flag belongs to the opaque list. Translucent and punch-through surfaces are not darkened by it.
- **One scale for the whole screen.** Every marked surface uses the same scale in one frame. This header does not cover the two-parameter mode, where each polygon carries a second set of colours for its marked pixels.
- **Change the scale only between renders.** The chip reads the scale while it draws. Wait for the render to finish (`sh4der_pvrx_wait_idle`) before you write a new one.
- **Decal textures do not darken.** The scale multiplies the vertex colours, so a texture drawn in decal mode, which ignores them, stays as it is. Use modulate.
- **Keep prisms convex and closed.** The count of faces in front is only right for a closed shape. `sh4der_modbox_extrude` needs a convex outline; split a concave puppet into convex pieces.
- **A prism near the camera.** `sh4der_modbox_project` refuses a prism with any corner closer than the near plane, and the whole prism is left out. Keep puppets far enough from the eye.
- **The light is fixed.** A prism pushed along a light takes its direction as fixed. Build it again if the light moves.
- **A volume is not a shadow method on its own.** A project decision excluded modifier volumes as the main shadow method. Use them as a mask, or for a showpiece like the puppets.

## Related

- [Film Negatives: the Picture Inverted by One Polygon's Blend](negative.md): another scene of the same disc.
- [X-Ray Silhouettes Behind Cover](xray.md): hidden layers shown by the order of depth tests, the other way to mark pixels with no stencil.
- [PVR fixed-function hacks](../research/pvr-fixed-function-hacks.md): the research page this effect comes from (trick 3, scene 11).
- [Genre guide: light and glow](../start-here/genre-light-and-glow.md).
