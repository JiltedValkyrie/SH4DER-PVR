---
title: "X-Ray Silhouettes Behind Cover"
tags: [effect, xray, depth, opaque, routine]
updated: 2026-12-07
sources: [include/sh4der_xray.h, test/xray_test.c, demo/pvrhacks/ph_scene.h, wiki/reference.md "The xray effect", wiki/research/pvr-fixed-function-hacks.md]
---
# X-Ray Silhouettes Behind Cover

![A hen behind a picket fence: where a plank covers her, her skeleton shows through it](../images/xray.png)

**What you will learn:** how to make a hidden part of a model (its skeleton, a dark ghost of its body) show only where something covers it, using nothing but the order of polygons in the opaque list; what each wrong order looks like; and how to check the picture against the expected result.
**For:** a programmer who wants a character behind a wall, a fence or a crate to show through it as an outline, a skeleton or a ghost, while it looks normal in the open.

> **In plain words.** A hen walks behind a picket fence. Where a plank covers her, you see her bones and a dark ghost of her body drawn on the plank. In the gaps between the planks, and once she walks out into the open, she is an ordinary hen again. There is no stencil buffer, no second pass over the screen and nothing read back: the graphics chip's depth test does it, because the hidden layers are sent with a depth test that passes only where they are *behind* something.

## Try this first

1. Draw everything in the **opaque list**, in this order: the scene (ground, fence, walls), then each hidden layer, then the model itself.
2. Make each hidden layer's header with `sh4der_xray_cxt(&cxt, SH4DER_XRAY_HIDDEN)`: depth compare LESS, depth write off.
3. Make the model's header with `sh4der_xray_cxt(&cxt, SH4DER_XRAY_SOLID)`: depth compare GREATER, depth write on (the usual setting).
4. Give each hidden layer one flat colour: a dark ghost of the body, then bones in a light colour, sent after the ghost so they draw over it.

Header: [sh4der_xray.h](../../include/sh4der_xray.h). The test program is `test/xray_test.c`, run by `make test`. The client is the BONE FENCE scene of the PVR hacks disc (`demo/pvrhacks/`). Guide: [What do you want to make?](../start-here/what-do-you-want.md).

## What it does

The opaque list is drawn in the order it is sent. At each pixel the chip keeps the depth and the colour of the last polygon that passed the depth test. A polygon with depth write off still paints the pixel when it passes, but leaves the stored depth as it was. Depth here is 1 / w, so a larger value is nearer, and the usual compare is GREATER.

| Step | Compare | Depth write | Where it ends up on screen |
|---|---|---|---|
| 1. The scene | GREATER | on | Everywhere, as usual. |
| 2. Each hidden layer | LESS | off | Only where something already drawn is nearer than the layer: behind the fence. In the open the layer is nearer than the ground, so it fails and draws nothing. |
| 3. The model | GREATER | on | Only where it is nearer than the scene: in the gaps and in the open. Behind the fence it fails, so the hidden layers drawn there stay. |

Because the hidden layers leave the depth alone, the model in step 3 is tested against the scene alone, not against its own ghost.

The header also has the same depth test in plain code: `sh4der_xray_tri` and `sh4der_xray_strip` draw projected triangles into an ID picture with any of the eight compares and depth write on or off, and `sh4der_xray_diff` compares two ID pictures while counting the samples next to an edge apart. Use it to check a frame read back from the console, or to preview a scene on a PC.

## When to use it

- A player or an enemy behind cover, shown as a silhouette, an outline or a skeleton.
- A ghost or "see through walls" look on anything with a frame of its own.
- Not for a layer that must be see-through (blended): the effect needs the opaque list. The chip-sorted translucent list and the punch-through list both ignore the compare you set.

## How to add it

What you need: your scene's polygons, the model, and the hidden layers built on the model's frame (a skeleton posed with the model, a copy of the body to draw in one flat colour).

### At load

1. Compile the scene's headers as usual.
2. For each hidden layer, call `pvr_poly_cxt_col` (or the textured form), then `sh4der_xray_cxt(&cxt, SH4DER_XRAY_HIDDEN)`, then `pvr_poly_compile`.
3. For the model, the same with `SH4DER_XRAY_SOLID`.

`sh4der_xray_cxt` returns 0 and changes nothing when the context is not for the opaque list or the kind is not one of the two.

### Each frame

4. Open the opaque list and send the scene.
5. Send each hidden layer, darkest first (the ghost, then the bones).
6. Send the model.
7. Close the list.

### Code sketch

```c
#include "sh4der_xray.h"

static pvr_poly_hdr_t hdr_scene, hdr_hidden, hdr_model;

void xray_headers(void) {
    pvr_poly_cxt_t cxt;

    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);
    pvr_poly_compile(&hdr_scene, &cxt);

    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);
    sh4der_xray_cxt(&cxt, SH4DER_XRAY_HIDDEN);   /* LESS, depth write off */
    pvr_poly_compile(&hdr_hidden, &cxt);

    pvr_poly_cxt_col(&cxt, PVR_LIST_OP_POLY);
    sh4der_xray_cxt(&cxt, SH4DER_XRAY_SOLID);    /* GREATER, depth write on */
    pvr_poly_compile(&hdr_model, &cxt);
}

void xray_draw(void) {
    pvr_list_begin(PVR_LIST_OP_POLY);
    pvr_prim(&hdr_scene, sizeof hdr_scene);   draw_scene();     /* your own */
    pvr_prim(&hdr_hidden, sizeof hdr_hidden); draw_ghost();     /* one flat dark colour */
    draw_bones();                                               /* same header, a light colour */
    pvr_prim(&hdr_model, sizeof hdr_model);   draw_model();
    pvr_list_finish();
}
```

### Settings

There are no tuning macros. The two kinds are fixed: HIDDEN is compare LESS with depth write off, SOLID is compare GREATER with depth write on. Use these through `sh4der_xray_cxt`.

The look comes from the layers you choose. In the BONE FENCE scene the ghost is a dark teal and the bones are a pale ice white, and the bones are sent after the ghost so they draw over it.

## The variants, and what each wrong order looks like

| Order | What you see |
|---|---|
| Scene, hidden layers, model | The effect: the hidden layers only behind cover. |
| Scene, model, hidden layers | The bones show through the model's own body everywhere, in the open too, because each bone is behind the model's front faces. |
| Scene, the model as the HIDDEN layer, the bones as SOLID | The reverse: a walking skeleton in the open, and a full-colour model behind cover. Send the model first, then the bones; the other way round, the body shows wherever a bone is in front of it. |
| The hidden layers in the translucent list with autosort on | Nothing is X-rayed: the sorted list uses its own compare and ignores yours. |

## Pitfalls

- **Use `PVR_DEPTHWRITE_ENABLE` and `PVR_DEPTHWRITE_DISABLE`, never true or false.** KallistiOS's `cxt.depth.write` holds the chip's write-disable bit, so `true` turns writes *off*. `sh4der_xray_cxt` sets both fields for you.
- **Set the compare and the write on every header.** A header left on KallistiOS's default is GREATER with write on: a hidden layer made that way is drawn everywhere.
- **The background plane counts as behind everything.** In the open, a hidden layer is tested against the ground or the background, which is further away, so it fails: that is what keeps it hidden in the open. A hidden layer over a pixel with nothing but the background also draws nothing.
- **Back faces of a hidden layer.** With culling off, a box's far faces also pass LESS behind cover. Give each layer one flat colour, so far faces look the same as near ones, or cull them on the SH-4 before sending.
- **Punch-through ignores the compare too.** Keep every hidden layer in the opaque list.
- **The model must come after its hidden layers.** A hidden layer sent after the model passes behind the model's own front faces and draws over its body (the second row of the table above).

## Related

- [Block characters [boxfig]](boxfig.md): boxes on a skeleton, the kind of model whose bones the BONE FENCE scene shows.
- [PVR fixed-function hacks](../research/pvr-fixed-function-hacks.md): the research page this trick comes from.
- [What do you want to make?](../start-here/what-do-you-want.md).
