---
title: "Packed normals and tiered vertex light [normal]: a normal in one word, one light or four per vertex"
tags: [effect, light, routine, kosmaths]
updated: 2026-12-06
sources: [third_party/kosmaths/include/kosmaths/ksma_normal.h, third_party/kosmaths/tests/host/normal_test.c, third_party/kosmaths/include/kosmaths/ksma_vertex.h]
---
# Packed normals and tiered vertex light [normal]: a normal in one word, one light or four per vertex

**What you will learn:** how a vertex's surface direction (its normal) is packed into 4 bytes instead of 12, how to light a vertex from that word, and how to choose between one light and four.
**For:** a programmer who lights a model's vertices every frame, with lights that move.

> **In plain words.** Every vertex has a normal: an arrow that says which way its bit of surface faces. You need it to work out how bright the vertex is. Stored as three decimal numbers it takes 12 bytes. Here it is one 32-bit word, 10 bits for each direction, and the brightness it gives is within one step of 255 of the exact one. Each model uses one of two lighting tiers: one sun plus flat ambient light, or up to four directional lights at once. Lights that never move are better worked out once and kept (see [static lights](../methods/static-lights.md)). This page is for lights that move.

## What it looks like

Nothing is drawn by this header. It gives each vertex a brightness byte from 0 (dark) to 255 (full), and the caller uses that byte in the vertex colour. A lit model is bright on the side that faces the light and falls off smoothly toward the far side.

## How to add it

1. **Pack the normals once, at load.** For each vertex's unit normal `n[3]`, call `ksma_normal_pack(n)`. It returns a `ksma_normal_t` (a `uint32_t`). Keep the array of words next to the vertex data: 4 bytes a vertex.
2. **Pick one tier for the whole model.** The tier is per model, never per vertex.
   - **One light (T1):** `ksma_normal_lit1(out, words, count, light, ambient, sun)`. `out` is one `uint8_t` a vertex. `light` is a unit vector toward the light.
   - **Up to four lights (T2):** build the light set once for the object with `ksma_normal_lights4_make(&L, lights, n)`, where `lights` is an array of `float[3]` unit vectors and `n` is 0 .. 4. Then call `ksma_normal_lit4(out4, words, count, &L)`, where `out4` is one `uint8_t[4]` a vertex. Each byte is the lit amount for one light. Mix those bytes with each light's colour yourself. This call loads XMTRX, so load your own matrix again afterwards.
3. **When the light moves, call again.** For T1 pass the new `light` each frame. For T2 rebuild the light set with `ksma_normal_lights4_make` each frame, then call `ksma_normal_lit4`.
4. **Octahedral meshes (optional).** If the mesh already goes through `ksma_vertex20_unpack` (`ksma_vertex.h`), its two floats `nu` and `nv` are an octahedral normal. `ksma_normal_oct_decode(nu, nv, n)` gives the unit vector, and no word is needed.
5. **Read a word as a float normal (optional).** `ksma_normal_unpack(word, out)` gives the unit normal as three floats.

Header: [ksma_normal.h](../../third_party/kosmaths/include/kosmaths/ksma_normal.h). Genre guide: [Light and glow](../start-here/genre-light-and-glow.md). Picker: [what do you want](../start-here/what-do-you-want.md).

## Tiers

| Tier | What it does | Call |
|---|---|---|
| T0 | a baked byte through two small tables, no normal at run time | the colour tables in `ksma_colour.h` |
| T1 | ambient plus one directional light | `ksma_normal_lit1` |
| T2 | up to four directional lights, one matrix transform a vertex | `ksma_normal_lit4` |
| T3 | specular and Fresnel | not in this header |

## Settings

There are no `SH4DER_*` macros here. The settings are the arguments you pass, and the one constant the word fixes.

| Name | Value | What it does |
|---|---|---|
| `KSMA_NORMAL_MAX` | 511 | The largest component, and the scale of the word. A component is round(n x 511). |
| `ambient` | 0 .. 1 | The brightness a vertex gets with no light on it. |
| `sun` | 0 .. 1 | The brightness added at full strength, when the light is straight onto the surface. The sum is clamped to 1. |
| `light` | unit vector | The direction from the surface toward the light. Pass it unit length. |
| `n` in `ksma_normal_lights4_make` | 0 .. 4 | How many of the four lights are set. A light that is not set has a zero vector and gives byte 0. |

## Pitfalls

- **XMTRX is clobbered by T2.** `ksma_normal_lit4` leaves its light matrix in XMTRX. Load your own matrix again before you transform anything else. `ksma_normal_lit1` and the scalar routines do not touch XMTRX.
- **Light vectors must be unit length.** The routines take them as they are.
- **Normals are not renormalised by the pack.** `ksma_normal_pack` clamps each component to -1 .. 1 and rounds. Pass it unit normals.
- **The word's components run -511 .. 511.** The value -512 is never written.
- **One tier per model.** Do not mix T1 and T2 vertices in one model.
- **Lights that do not move are made once.** A light fixed at build time is worked out once and kept. See [static lights](../methods/static-lights.md).
- **Alignment.** The word array needs 4-byte alignment. The byte outputs need 1 byte, and the rows of `lit4` output need 4.
- **Check the match.** The T1 and T2 bytes are within one step of 255 of the float normal's result. Test a new mesh against the float loop before you trust it.

## Variants

- **Plain-C references.** `ksma_normal_lit1_c` and `ksma_normal_lit4_c` are the reference routines the SH-4 paths are checked against. They run on a host and give the same bytes within one step of 255.
- **Float normal.** If the mesh has no word, keep the float normal and use the same light sum in your own loop.

## Related

- [Normal map [normalmap]](normalmap.md): relief on a flat surface, lit by a moving light, using blend passes.
- [Static lights](../methods/static-lights.md): what to do with a light that does not move.
- [Light and glow (genre guide)](../start-here/genre-light-and-glow.md) and [what do you want](../start-here/what-do-you-want.md).
- Header: [ksma_normal.h](../../third_party/kosmaths/include/kosmaths/ksma_normal.h). Host test: `third_party/kosmaths/tests/host/normal_test.c`.
