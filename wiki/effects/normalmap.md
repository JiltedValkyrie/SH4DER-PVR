---
title: "Normal map [normalmap]: relief on a flat surface, lit by a moving light with blend passes"
tags: [effect, normalmap]
updated: 2026-12-06
sources: [include/sh4der_normalmap.h, README.md "The normal map effect", AGENTS.md "Call order: normal map (highlight power 2)", demo/torchwalk_ab.c]
---
# Normal map [normalmap]: relief on a flat surface, lit by a moving light with blend passes

**What you will learn:** how to light a normal map with plain blend passes instead of the PVR's bump unit, the order to make and send the passes in, and the settings.
**For:** a programmer who wants relief on a large flat surface, such as a floor or a wall, lit by a torch or another moving light.

> **In plain words.** A normal map is a picture that stores which way each tiny patch of a surface faces. This effect lights that picture with a moving torch, so a flat floor looks grooved, and the grooves catch the light as the torch moves. It does not use the PVR's [bump unit](../glossary.md). It draws a few grey pictures over the floor, each adding a little light from one direction, so every lit spot costs several extra draws. Use it for a big flat surface under a light that moves.

## What it looks like

A flat floor or wall with ribs and grooves that show as bands of light and dark. The bands slide as the light moves past, so the relief looks real while the picture underneath stays flat.

## How it works

The highlight is (N.H)^2, where H is the half vector between the light and the eye. The client makes nine 8-bit grey maps from the decoded normals: three squares (Nx^2, Ny^2, Nz^2), and three signed products (NxNy, NxNz, NyNz), each in a plus copy and a minus copy. Each cell takes at most six of them, the copy its light's sign asks for. The passes add onto a flat level kept at half, and then the picture is multiplied on twice, so a flat texel keeps its picture and a slope facing the half vector goes up to twice it. The normals stay decoded in RAM, so no video memory is needed for them.

## How to add it

Header: [sh4der_normalmap.h](../../include/sh4der_normalmap.h). The worked example is `demo/torchwalk_ab.c`.

1. **Make the normal map once, at load.** Either write it from a height map with `sh4der_normalmap_from_height(out, height, side, relief)`, or load a pvrtex normal map in the same layout. `out` is a `uint16_t` array of `side x side` texels, aligned to 32 bytes so `pvr_txr_load` can upload it. `height` is an 8-bit height map, rows from the top, edges wrapping. `side` is a power of two up to 256. `relief` is the depth of the full 0 .. 255 height range in texels (a groove 2 texels deep between 0 and 255 is `2.0`). The texels are twiddled, and there are no mip levels.
2. **Decode the normals for the CPU.** `sh4der_normalmap_normal_decode(normals, out, side)` writes three bytes a texel (x along +u, y up the image, z out of the surface) into `normals`, which holds `3 * side * side` bytes.
3. **Make the nine grey maps and the grey ramp.** The header does not build the grey maps; the client does it from the decoded normals. The nine maps are Nx^2, Ny^2 and Nz^2, and the products NxNy, NxNz and NyNz, each as a plus copy and a minus copy (3 + 6). Nx^2 and Ny^2 are divided by their largest value over the map; Nz^2 is used as it is (its largest is 1). A product map is 0.5 + 0.5 x (product / its largest absolute value) in the plus copy and 0.5 - 0.5 x (the same) in the minus copy. Each map is `side x side` bytes. Index a texel with `sh4der_normalmap_twiddle(x, y)` and upload each map with `pvr_txr_load`. Then set the palette with `sh4der_normalmap_grey_palette(bank)`, which writes 256 RGB565 entries into one palette bank.
4. **Compile the two translucent headers.** Both go on the translucent list, with depth test GEQUAL and no depth write.
   - **Grey pass (add):** one header for each grey map. Palette 8 bits a texel, texture environment MODULATE (the vertex colour is the pass's weight), source blend ONE, destination blend ONE.
   - **Picture (multiply):** the picture's own texture, MODULATE, source blend DESTCOLOR and destination blend DESTCOLOR. In the PVR's terms, the destination factor here is the source colour, so the pair gives twice picture times level.
   Compile each with `pvr_poly_compile`, and check it before use with `sh4der_poly_hdr_ok` on its eight words (copy the header into a word array with `memcpy` first; the header does this for you in `sh4der_normalmap_send_header`).
5. **Each surface: a frame.** Fill a `sh4der_normalmap_frame_t`: `t` is the world direction of +u, `b` is the world direction of +v (the way image rows run), and `n` is the normal toward the viewer, all unit length. Set `flip = sh4der_normalmap_frame_flip(t, b, n)`. It returns 1 when `t` x `b` points along `n`, and 0 when it points against it. A pvrtex map on a floor gives 0.
6. **Each frame, each cell.** Cut the floor into cells, one light each. For each cell:
   - `sh4der_normalmap_toward(point, light_pos, out)` gives the unit direction from the point to the light.
   - Work out the half vector of that direction and the eye, in the texel frame.
   - Work out the weight of each grey pass that would change a byte, and `k`, what a flat texel loses at full strength. Only passes that change a byte are sent.
   The per-cell arithmetic is the client's. The comment above the grey-pass code in `demo/torchwalk_ab.c` shows it.
7. **Draw in this order.**
   1. **Flat level.** The cell on the opaque list, untextured, at level 0.5 times (1 minus strength times `k`).
   2. **Grey passes.** For each grey map, call `sh4der_normalmap_send_header(&hdr)` once for the run of cells that use it. It returns 1 when the header was sent, and 0 for a header that was never compiled. Then send each cell's fan with `sh4der_normalmap_send_fan(verts, n)`. Each vertex is a `sh4der_normalmap_vert_t` (x, y, z = 1 / w, u, v, and the colour). The vertex colour is the pass's weight at that corner times the strength.
   3. **Picture.** The cell again through the picture header, lit per vertex the same way as the base.
   For one polygon, `sh4der_normalmap_submit_fan(hdr, v, n)` sends the header check and the fan together. It is slower when many polygons share one header.
8. **Set the strength.** The client scales the highlight by `SH4DER_NORMALMAP_STRENGTH` and by anything else it needs: the torch's cone, its range and a gunfire flash.

## Settings

| Macro or argument | Value | What it does |
|---|---|---|
| `SH4DER_NORMALMAP_STRENGTH` | 0.65 | The strength of the highlight at full light. The client scales it (the torch walk scales it by the torch's cone and range). |
| `SH4DER_NORMALMAP_MAX_FAN` | 12 | The most corners a fan sent by `sh4der_normalmap_send_fan` may have. A fan of fewer than 3 corners, or more than this, sends nothing. |
| `side` | a power of two, up to 256 | The map's side, in `sh4der_normalmap_from_height` and `sh4der_normalmap_normal_decode`. |
| `relief` | a float | The depth of the full height range in texels, for `sh4der_normalmap_from_height`. |
| `flip` | 0 or 1 | Turns the azimuth round. Set it with `sh4der_normalmap_frame_flip`. |

## Variants

- **Lit on the CPU, per vertex.** For a mesh that is cut finely enough, skip the passes and light each vertex: `sh4der_normalmap_normal_at(normals, side, u, v, out)` reads the normal at picture coordinates (1 is one texture width, and the coordinates wrap). `sh4der_normalmap_vertex_light(n_tex, &frame, light, &hot)` returns `delta`, the difference between the slope's N.L and the flat N.L, and writes `hot`, the highlight the slope adds. Add `envelope x (kd x delta + ks x hot)` to the vertex colour. The torch walk uses `kd` 1.3 and `ks` 2.5, as the header's note says. Both routines are plain maths and run on a host.
- **One polygon.** `sh4der_normalmap_submit_fan` sends a header check and one fan together.

## Pitfalls

- **Wrong direction.** If the highlight moves the wrong way on a surface, set `frame.flip` to 1. `sh4der_normalmap_frame_flip` gives the right value when `t`, `b` and `n` are correct.
- **Fill.** Each lit cell takes up to eight passes: the flat level, up to six grey passes, and the picture. Each lit pixel is filled that many times, so keep the lit area small.
- **Banding.** The grey ramp is RGB565, so the greys come in steps and the highlight can band.
- **Moving light.** Every step of a moving light makes the per-cell weights and `k` again. Keep the light fixed at build time where you can. The torch is a moving light by design. See [static lights](../methods/static-lights.md).
- **Sending.** Keep a fan to 12 corners or fewer, and check each header with `sh4der_poly_hdr_ok` before a strip is sent under it. The send functions are Dreamcast-only; the decode, the texel, the frame and the vertex light build on a host.
- **Palette.** `sh4der_normalmap_grey_palette` sets the palette format for every bank: a client with other palettes keeps them RGB565.

## Related

- [Packed normals and tiered vertex light [normal]](normal-light.md): the normals a model is lit from when the light moves and the model is not a flat surface.
- [Screen spotlight](torch.md): the torch that moves the light.
- [Normal map compare chain [bump]](../shadows/bump-compare-chain.md): a different use of the PVR's bump unit, to compare a shadow map per pixel.
- [Static lights](../methods/static-lights.md).
- AGENTS.md "Call order: normal map (highlight power 2)", and README "The normal map effect".
