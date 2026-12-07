---
title: "Shell fur [fur]"
tags: [effect, fur, surface, routine]
updated: 2026-12-06
sources: [include/sh4der_fur.h, include/sh4der_core.h, test/fur_test.c, demo/fur/fur.c, README.md "The fur effect"]
---
# Shell fur [fur]

![A sphere shaded plain on the left and with shell fur on the right](../images/fur.png)

**What you will learn:** how a mesh gets a furry look from stacked copies of itself, the calls in order, and what each setting does.
**For:** a programmer adding an animal, a plush toy, a moss ball or a carpet.

## What it is

The Dreamcast's graphics chip (the PVR; see the [glossary](../glossary.md)) cannot draw thousands of single hairs, so we fake them. First you draw the mesh once as a solid skin. Then you draw it again several times. Each copy (a "shell") sits a little further out from the surface, is a little fainter, and is pulled down a little by gravity. Every shell wears the same texture: tiny dots with see-through gaps around them. Because the dots sit at the same place on every shell, a stack of dots reads as one hair.

**What it looks like:** a soft, fuzzy coat whose tips hang down a little, with darker roots if you ask for them.

## The variants

| Variant | What it does | Call |
|---|---|---|
| **Grey fur** | Every shell is drawn in the vertex's grey lighting level | `sh4der_fur_argb` |
| **Coloured fur** | The same, but the grey scales a fur colour of your own (0xRRGGBB) | `sh4der_fur_argb_rgb` |
| **Darker roots** | Setting `root` below 1 makes the fur near the skin darker than the tips, as real hair shades itself | the `root` field |

For fur on an animal built from boxes, with patches of colour, see [boxfur](boxfur.md). It uses this header for its shells.

## Try this first

1. Call `sh4der_fur_init(&p)`. That gives 16 shells, length 0.25, sway 0.05 and ambient 0.3. Then set `p.root = 0.6f` for darker roots (the demo's choice).
2. Make a 64 x 64 hair texture in ARGB4444 (16 bits a texel: 4 bits each of alpha, red, green and blue) with `sh4der_fur_texture(texels, 64 * 64, seed, 35)`. The 35 means 35 in every 100 texels are hairs. Tile it 4 times around the mesh.
3. Draw the skin opaque and untextured. Then draw shells 1 to 15 on the translucent list (the list of blended polygons) with the hair texture.
4. Keep fur on things that are small on screen. Time your frame at a few shell counts before you choose how many to use.

Header: [include/sh4der_fur.h](../../include/sh4der_fur.h). Scene: `demo/fur/fur.c`, a spinning ball split by a line down the middle, with fur off on the left and on on the right. Guide: [Surfaces and materials](../start-here/genre-surfaces-and-materials.md).

## How to add it

1. **At load:**
   - Declare `sh4der_fur_params_t p;`, call `sh4der_fur_init(&p);`, then change any fields you want. `sh4der_fur_ok(&p)` returns 1 when every field is in range.
   - Make the texture with `sh4der_fur_texture(uint16_t *texels, uint32_t count, uint32_t seed, uint32_t cover)`, or one texel at a time with `sh4der_fur_texel(index, seed, cover)`. `cover` is the share of texels that are hair, from 0 to 100 (35 means 35 in every 100). The noise has no pattern in any direction, so it works whether the texture is stored in plain rows or twiddled (the graphics chip's preferred texel order; see the [glossary](../glossary.md)). Upload it as ARGB4444; at 64 x 64 that is 8,192 bytes.
   - Set up two polygon headers (the block of settings the graphics chip reads before a group of polygons: texture, blend, culling) with `pvr_poly_compile`. One is for the skin: opaque and untextured. The other is for the shells: translucent, textured, with the texture's alpha multiplied by the vertex colour's (`PVR_TXRENV_MODULATEALPHA`), and no back-face culling.
2. **Every frame, for each vertex:** call `uint32_t grey = sh4der_fur_grey(light, normal, p.ambient)`. `light` is the unit direction from the surface to the lamp, and `normal` is the vertex's unit normal. All the shells share this grey.
3. **The skin (shell 0):** draw the mesh opaque in its grey.
4. **Each shell `i` from 1 to `p.shells - 1`:**
   - Call `sh4der_fur_shell_t s; sh4der_fur_shell(&s, &p, i);`. It gives `puff` (how far out the shell sits), `droop` (gravity's share), `alpha` and `dark` (the root darkening).
   - Call `shz_vec3_t pull = sh4der_fur_droop(&s, gravity);` and put it into your matrix as one translation, for example with `shz_xmtrx_translate`. Every vertex of the shell moves by the same amount.
   - For each vertex: its position is `sh4der_fur_strand(pos, normal, s.puff)` put through that matrix; its colour is `sh4der_fur_argb(&s, grey)` (or `sh4der_fur_argb_rgb(&s, grey, rgb)`); its texture coordinates are the same as on every other shell.
   - Send the shell as triangle strips on the translucent list. The store-queue sender in [Store-queue vertex submit](../methods/sq-vertex-submit.md) suits this well.

## Settings

A layer below is a shell's place out from the skin, as a share of the length: the skin is layer 0 and the outermost shell is layer 1.

| Macro or field | Value | Meaning |
|---|---|---|
| `SH4DER_FUR_SHELLS_MAX` | 64 | The most shells the routines accept |
| `SH4DER_FUR_DARK_ONE` | 256 | The value of a shell's `dark` that means full brightness |
| `shells` | 16 | Layers drawn, the skin included |
| `length` | 0.25 | How far out layer 1 reaches, in mesh units |
| `sway` | 0.05 | How strongly gravity pulls the tips (sway x gravity x layer cubed) |
| `ambient` | 0.3 | The light a vertex still gets when it faces away from the lamp, 0 to 1 |
| `root` | 1.0 (the demo uses 0.6) | Brightness at the skin compared with the tips; lower makes the roots darker |

Shell `i` sits at layer `i / shells`, so the last shell stays below 1 and keeps some alpha. A shell's alpha is `1 - layer`.

## Pitfalls

- **Draw an opaque skin first.** Without it you can see through the mesh between the hairs. The skin also writes depth, so shells on the far side of the mesh are hidden.
- **Use the same texture coordinates on every shell**, or the dots do not stack up into hairs.
- **Use unit normals and a unit light direction.** Scaled normals give the wrong reach and the wrong grey.
- **Light once per frame, not once per shell.** `sh4der_fur_grey` runs for each vertex, once per frame. With a lamp that does not move and a mesh that does not turn, work it out once and keep it ([static lights](../methods/static-lights.md)).
- **Every shell redraws the mesh's whole area on screen.** Keep fur on small things, and few of them. A lot of see-through fur in one 32 x 32 pixel screen tile (the graphics chip draws the screen tile by tile) is slow.
- **Strip end flags.** When you build vertex records by hand, every record of a strip except the last holds `PVR_CMD_VERTEX`, and the last holds the end-of-strip flag (`PVR_CMD_VERTEX_EOL`). Both flags come from KallistiOS. A flags word left at zero ends the whole list, and everything after it is lost.

## See also

- [boxfur](boxfur.md): fur on an animal built from boxes.
- [Light through thin parts](sss.md)
- [Normal map](normalmap.md)
- [Static lights](../methods/static-lights.md)
