---
title: "Normal map [normalmap]: relief on a flat surface, lit by a moving light with blend passes"
tags: [effect, normalmap]
updated: 2026-12-06
sources: [include/sh4der_normalmap.h, README.md "The normal map effect", AGENTS.md "Call order: normal map (highlight power 2)", demo/torchwalk_ab.c]
---
# Normal map [normalmap]: relief on a flat surface, lit by a moving light with blend passes

![A normal-mapped tile lit by a moving light](../images/normalmap.gif)

**What you will learn:** how to light a normal map with plain blend passes instead of the bump unit of the PVR (the Dreamcast's graphics chip), the order to make and draw the passes in, and the settings.
**For:** a programmer who wants relief on a large flat surface, such as a floor or a wall, lit by a torch or another moving light.

> **In plain words.** A normal map is a picture that stores which way each tiny patch of a surface faces. This effect lights that picture with a moving torch, so a flat floor looks grooved, and the grooves catch the light as the torch moves. It does not use the PVR's [bump unit](../glossary.md). Instead it draws a few grey pictures over the floor, each adding a little light from one direction, so every lit spot costs several extra draws. Use it for a big flat surface under a light that moves.

## What it looks like

A flat floor or wall with ribs and grooves that show as bands of light and dark. The bands slide as the light moves past, so the relief looks real while the picture underneath stays flat.

## How it works

The highlight is (N.H)^2. N is the surface's normal (the arrow that says which way the patch faces). H is the half vector, the direction halfway between the light and the eye. N.H is the dot product of the two, a number that is large when they line up.

Each normal has three parts, Nx, Ny and Nz. They say how far the normal points along each of the three directions. A texel is one pixel of a texture. The client makes nine 8-bit grey maps from the decoded normals. A grey map is a picture in which each texel's grey level stores one number. Three of the maps are squares: Nx^2, Ny^2 and Nz^2. The other six are products: NxNy, NxNz and NyNz. Each product comes as a plus copy and a minus copy. A cell uses at most six of the nine maps.

Which copy a cell uses depends on the half vector H. H is the direction halfway between the light and the eye: add the two directions and make the sum unit length. Take H in the texel frame, so that it has three parts, along `t`, along `b` and along `n`. The `b` part takes its sign from `flip`. For each product, multiply the two parts of H that it is made from (`t` and `b`, `t` and `n`, or `b` and `n`), and look at the sign of the result. If the result is zero or more, the cell uses the plus copy. If it is below zero, the cell uses the minus copy.

The grey passes add their light onto a flat base level of one half, a middle grey that adds no light by itself. Then the picture is drawn over it with a multiply blend, where each picture pixel is multiplied by the level under it. That gives twice the picture times the level. A flat texel therefore keeps its own picture, and a slope that faces the half vector comes out up to twice as bright. The normals stay decoded in RAM, so they need no video memory.

## How to add it

Header: [sh4der_normalmap.h](../../include/sh4der_normalmap.h). The worked example is `demo/torchwalk_ab.c`.

1. **Make the normal map once, at load.** Either write it from a height map with `sh4der_normalmap_from_height(out, height, side, relief)`, or load a pvrtex normal map (a texture file in KallistiOS's format) in the same layout. `out` is a `uint16_t` array of `side x side` texels, aligned to 32 bytes so that `pvr_txr_load` can upload it. `height` is an 8-bit height map, with rows from the top and edges that wrap round. `side` is a power of two, up to 256. `relief` is the depth, in texels, of the full 0 .. 255 height range. For example, a groove 2 texels deep between 0 and 255 is `2.0`. The texels are twiddled (stored in the PVR's swizzled order), and the map has no mipmap levels.
2. **Decode the normals for the CPU.** Call `sh4der_normalmap_normal_decode(out, tw, side)`. Here `out` is a byte buffer that receives the normals, and `tw` is the twiddled normal map from step 1. The buffer holds `3 * side * side` bytes, which is three for each texel. The three bytes are x along +u, y up the image, and z out of the surface.
3. **Make the nine grey maps and the grey ramp.** The header does not build the grey maps. Your client does that from the decoded normals. The nine maps are Nx^2, Ny^2 and Nz^2, and the products NxNy, NxNz and NyNz, each as a plus copy and a minus copy. That is 3 squares and 6 products.
   - Nx^2 and Ny^2 are divided by their largest value over the map. Nz^2 is used as it is, because its largest value is 1.
   - A product map is 0.5 + 0.5 x (product / its largest absolute value) in the plus copy, and 0.5 - 0.5 x (the same) in the minus copy.
   - Each map is `side x side` bytes. Index a texel with `sh4der_normalmap_twiddle(x, y)`, and upload each map with `pvr_txr_load`.
   - Set the palette with `sh4der_normalmap_grey_palette(bank)`. It writes 256 RGB565 entries (16-bit colours) into one palette bank.
4. **Compile the two translucent headers.** Both go on the translucent list (the list drawn after the solid objects, for see-through things), with the depth test GEQUAL (the PVR's "greater or equal" test) and no depth writing.
   - **Grey pass (add):** make one header for each grey map. A pass is one drawing of a cell with one grey map. The grey map's texels are 8-bit values that index a palette (a table of colours), the texture environment is MODULATE (the vertex colour is the pass's weight), source blend ONE and destination blend ONE.
   - **Picture (multiply):** use the picture's own texture, MODULATE, source blend DESTCOLOR and destination blend DESTCOLOR. DESTCOLOR takes the colour already in the frame in the source slot, and the incoming (source) colour in the destination slot. Here the source slot therefore takes the flat level, and the destination slot takes the picture. Together the two terms give twice (picture times level).
   Compile each header with `pvr_poly_compile`. Check it before use with `sh4der_poly_hdr_ok`. The header is eight 32-bit words, so copy it into a word array with `memcpy` first. `sh4der_normalmap_send_header` does this copy for you.
5. **For each surface, fill in a frame.** Fill a `sh4der_normalmap_frame_t`. `t` is the world direction of +u (the way the texture runs across, left to right), `b` is the world direction of +v (the way the texture's rows run, top to bottom), and `n` is the normal pointing toward the viewer. All three must be unit length. Then set `flip = sh4der_normalmap_frame_flip(t, b, n)`. It returns 1 when `t` x `b` (their cross product) points along `n`, and 0 when it points against it. A pvrtex map on a floor gives 0.
6. **Each frame, for each cell.** Cut the floor into cells (square pieces of the surface), and work out one light for each cell. For each cell:
   - `sh4der_normalmap_toward(point, light_pos, out)` gives the unit direction from the point to the light.
   - Work out the half vector of that direction and the direction to the eye (the viewer's position), in the frame of the texture, using `t`, `b` and `n` from step 5. The half vector is the direction halfway between the two.
   - Work out the weight of each grey pass that would change a byte. Only passes that change a byte are sent.
   - Work out `k`, the amount the flat level takes off at full strength. It is `SH4DER_NORMALMAP_STRENGTH` (times the demo's highlight gain, which is 1 in the demo) multiplied by the square of the N.H term for the flat texel, plus the weight of each product pass the cell uses. A flat texel reads 0.5 on every product map, so each product pass adds light to a flat patch. Taking `k` off the flat level keeps a flat patch at its picture. Each corner's own strength is not part of `k`. It is applied when the cell is drawn.
   The arithmetic for each cell is yours to write. The comment above the grey-pass code in `demo/torchwalk_ab.c` shows it.
7. **Draw in this order.**
   1. **Flat level.** Draw the cell on the opaque list, untextured, at level 0.5 times (1 minus strength times `k`).
   2. **Grey passes.** For each grey map, call `sh4der_normalmap_send_header(&hdr)` once for the run of cells that use that map. It returns 1 when the header was sent, and 0 for a header that was never compiled. Then send each cell's fan with `sh4der_normalmap_send_fan(verts, n)`. A fan is one polygon's corners, sent in order. Each vertex is a `sh4der_normalmap_vert_t`, holding x, y, z (which is 1 / w), u, v and the colour. The vertex colour is the pass's weight at that corner, times the strength.
   3. **Picture.** Draw the cell again through the picture header, lit for each vertex in the same way as the base.
   For a single polygon, `sh4der_normalmap_submit_fan(hdr, v, n)` checks the header and sends the fan in one call. It is slower when many polygons share one header.
8. **Set the strength.** Scale the highlight by `SH4DER_NORMALMAP_STRENGTH`. Then give each corner of a cell its own strength. The client works that out from things such as the torch's cone, its range and a gunfire flash, and the corner's strength multiplies the pass weights when the cell is drawn.

## Settings

| Macro or argument | Value | What it does |
|---|---|---|
| `SH4DER_NORMALMAP_STRENGTH` | 0.65 | The strength of the highlight at full light. The torch walk multiplies the highlight by it, and separately by each corner's strength, which takes in the torch's cone, the gunfire and the range fade. |
| `SH4DER_NORMALMAP_MAX_FAN` | 12 | The most corners a fan sent by `sh4der_normalmap_send_fan` may have. A fan of fewer than 3 corners, or more than this, sends nothing. |
| `side` | a power of two, up to 256 | The side of the map, in texels, for `sh4der_normalmap_from_height` and `sh4der_normalmap_normal_decode`. |
| `relief` | a float | The depth of the full height range, in texels, for `sh4der_normalmap_from_height`. |
| `flip` | 0 or 1 | Turns the highlight's direction round across the surface. Set it with `sh4der_normalmap_frame_flip`. |

## Variants

- **Lit on the CPU, per vertex.** For a mesh that is cut finely enough, skip the passes and light each vertex instead. `sh4der_normalmap_normal_at(normals, side, u, v, out)` reads the normal at picture coordinates. A coordinate of 1 is one texture width, and the coordinates wrap round.
  `sh4der_normalmap_vertex_light(n_tex, &frame, light, &hot)` returns `delta`, the difference between the slope's N.L and the flat surface's N.L. N.L is the dot product of the normal and the direction to the light. The function also writes `hot`, the highlight that the slope adds. Its highlight is the sixteenth power of N.L minus the sixteenth power of the flat N.L, never below 0. Each N.L is clamped to the range 0 to 1 before it is raised to the sixteenth power. A texel whose own N.L is 0 or less gets no highlight. A light behind the flat surface still lights a texel tilted toward it.
  Then add `envelope x (kd x delta + ks x hot)` to the vertex colour. Here `envelope` is a strength the client sets for that vertex. `kd` weights the diffuse part (`delta`) and `ks` weights the highlight (`hot`). The torch walk uses `kd` 1.3 and `ks` 2.5, as the header's note says. Both routines are plain maths and run on a host.
- **One polygon.** `sh4der_normalmap_submit_fan` checks the header and sends one fan in one call.

## Pitfalls

- **Wrong direction.** If the highlight moves the wrong way across a surface, set `frame.flip` to 1. `sh4der_normalmap_frame_flip` gives the right value when `t`, `b` and `n` are correct.
- **Drawing cost.** Each lit cell takes up to eight passes: the flat level, up to six grey passes, and the picture. Each lit pixel is drawn that many times, so keep the lit area small.
- **Banding.** The grey ramp is RGB565, so the greys come in steps. The highlight can show visible bands.
- **Moving light.** Every step of a moving light works out the per-cell weights and `k` again. Keep the light fixed at build time where you can. The torch is a moving light by design. See [static lights](../methods/static-lights.md).
- **Sending.** Keep each fan to 12 corners or fewer. Check each header with `sh4der_poly_hdr_ok` before a strip is sent under it. The send functions run on the Dreamcast only. The decode, the texel, the frame and the vertex light also build on a host.
- **Palette.** `sh4der_normalmap_grey_palette` sets the palette format for every bank. A client that has other palettes must keep them in RGB565 too.

## Related

- [Packed normals and tiered vertex light [normal]](normal-light.md): the normals a model is lit from when the light moves and the model is not a flat surface.
- [Screen spotlight](torch.md): the torch that moves the light.
- [Normal map compare chain [bump]](../shadows/bump-compare-chain.md): a different use of the PVR's bump unit, to compare a shadow map per pixel.
- [Static lights](../methods/static-lights.md).
- The call order is also set out in `AGENTS.md`, under "Call order: normal map (highlight power 2)". The README has a section called "The normal map effect".
