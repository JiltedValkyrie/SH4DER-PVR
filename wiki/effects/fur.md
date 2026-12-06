---
title: "Shell fur [fur]"
tags: [effect, fur, surface, routine]
updated: 2026-12-06
sources: [include/sh4der_fur.h, test/fur_test.c, demo/fur/fur.c, README.md "The fur effect"]
---
# Shell fur [fur]

**What you will learn:** how a mesh gets a furry look from stacked copies of itself, and what each setting does.
**For:** a programmer adding an animal, a plush toy, a moss ball or a carpet.

## What it is

The graphics chip cannot grow hairs, so we fake them. Draw the mesh once as a solid skin. Then draw it again and again, each copy (a "shell") a little further out, a little fainter, and tugged a little by gravity. Every shell wears a texture full of tiny dots with holes round them. The dots line up from one shell to the next, so a stack of dots reads as one hair.

**What it looks like:** a soft, fuzzy coat whose tips sway down, with darker roots if you ask for them.

## The variants

| Variant | What it does | Call |
|---|---|---|
| **Grey fur** | Every shell in the vertex's light grey | `sh4der_fur_argb` |
| **Coloured fur** | The same, scaling a fur colour of your own (0xRRGGBB) | `sh4der_fur_argb_rgb` |
| **Root darkening** | `root` below 1 makes the skin end darker than the tips, as real hair shades itself | the `root` field |

For fur on a block animal (boxes as cells, patch colours), see [boxfur](boxfur.md), which uses this header for its shells.

## Try this first

1. `sh4der_fur_init(&p)`: 16 shells, length 0.25, sway 0.05, ambient 0.3. Then set `p.root = 0.6f` for darker roots (the demo's choice).
2. A 64 x 64 ARGB4444 hair texture: `sh4der_fur_texture(texels, 64 * 64, seed, 35)` (35 in 100 texels are hairs), tiled 4 times round the mesh.
3. Draw the skin opaque and untextured, then shells 1 to 15 on the translucent list with the hair texture.
4. Keep it on things small on screen; time your frame at 8, 12 and 16 shells before you pick.

Header: [include/sh4der_fur.h](../../include/sh4der_fur.h). Scene: `demo/fur/fur.c`, a spinning ball split by a divider, fur off on the left and on on the right. Guide: [Surfaces and materials](../start-here/genre-surfaces-and-materials.md).

## How to add it

1. **At load:**
   - `sh4der_fur_params_t p; sh4der_fur_init(&p);` then change fields; `sh4der_fur_ok(&p)` returns 1 when every field is in range.
   - Make the texture: `sh4der_fur_texture(uint16_t *texels, uint32_t count, uint32_t seed, uint32_t cover)` (or `sh4der_fur_texel(index, seed, cover)` one at a time). `cover` is 0 to 100. The noise has no layout, so it works plain or twiddled. Upload it as ARGB4444 (8,192 bytes at 64 x 64).
   - Compile two headers: the skin (opaque, untextured) and the shells (translucent, textured, `PVR_TXRENV_MODULATEALPHA`, no culling).
2. **Once a frame, per vertex:** `uint32_t grey = sh4der_fur_grey(light, normal, p.ambient)`. `light` is the unit direction from the surface to the lamp; `normal` is unit. Every shell shares this grey.
3. **The skin (shell 0):** draw the mesh opaque in its grey.
4. **Each shell `i` from 1 to `p.shells - 1`:**
   - `sh4der_fur_shell_t s; sh4der_fur_shell(&s, &p, i);` gives `puff` (how far out), `droop`, `alpha` and `dark`.
   - `shz_vec3_t pull = sh4der_fur_droop(&s, gravity);` and fold it into your matrix as one translation (for example `shz_xmtrx_translate`): every vertex of the shell moves the same.
   - Per vertex: position `sh4der_fur_strand(pos, normal, s.puff)` through that matrix, colour `sh4der_fur_argb(&s, grey)` (or `sh4der_fur_argb_rgb(&s, grey, rgb)`), and the same texture coordinates as every other shell.
   - Send the shell as strips on the translucent list (the store-queue sender in [sq vertex submit](../methods/sq-vertex-submit.md) suits it).

## Settings

| Macro or field | Value | Meaning |
|---|---|---|
| `SH4DER_FUR_SHELLS_MAX` | 64 | Most shells the routines accept |
| `SH4DER_FUR_DARK_ONE` | 256 | A shell's `dark` for full brightness |
| `shells` | 16 | Layers drawn, the skin included |
| `length` | 0.25 | Reach at layer 1, in mesh units |
| `sway` | 0.05 | Gravity's pull on the tips (sway x gravity x layer cubed) |
| `ambient` | 0.3 | Light a vertex has facing away from the lamp, 0 to 1 |
| `root` | 1.0 (the demo uses 0.6) | Brightness at the skin against the tips; lower darkens the roots |

Shell `i` sits at layer `i / shells`, so the last shell stays under 1 and keeps some alpha. Its alpha is `1 - layer`.

## Pitfalls

- **Draw an opaque skin first.** Without it the mesh is see-through between the hairs. The skin also writes depth, so shells behind it are hidden.
- **Share texture coordinates across shells**, or the dots do not stack into hairs.
- **Unit normals and a unit light.** Scaled normals give the wrong reach and the wrong grey.
- **Light once a frame, not once a shell.** `sh4der_fur_grey` is per vertex per frame. With a still lamp and a mesh that does not turn, make it once and keep it ([static lights](../methods/static-lights.md)).
- **Every shell is a full pass over the mesh's screen area.** Keep fur on small things, and few of them; a lot of translucent fur in one screen tile is slow.
- **Strip flags.** Every record of a strip but the last holds `PVR_CMD_VERTEX`; a zeroed flags word ends the whole list.

## See also

- [boxfur](boxfur.md): fur on a block animal.
- [Light through thin parts](sss.md)
- [Normal map](normalmap.md)
- [Static lights](../methods/static-lights.md)
