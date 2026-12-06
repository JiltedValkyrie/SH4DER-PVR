---
title: "Packed normals and tiered vertex light [normal]: a normal in one word, one light or four per vertex"
tags: [effect, light, routine, kosmaths]
updated: 2026-12-06
sources: [third_party/kosmaths/include/kosmaths/ksma_normal.h, third_party/kosmaths/tests/host/normal_test.c, third_party/kosmaths/include/kosmaths/ksma_vertex.h]
---
# Packed normals and tiered vertex light [normal]: a normal in one word, one light or four per vertex

**What you will learn:** how to store each vertex's normal (the arrow that says which way its piece of surface faces) in 4 bytes instead of 12, how to work out each vertex's brightness from that word, and how to choose between one light and four.
**For:** a programmer who lights a model's vertices every frame, with lights that move.

> **In plain words.** Every vertex has a normal: an arrow that says which way its bit of surface faces. You need it to work out how bright the vertex is. Stored as three decimal numbers it takes 12 bytes. Here it is one 32-bit word, with 10 bits for each direction, and the brightness it works out is within one step on the 0 to 255 brightness scale of the result a full-precision normal gives. Each model uses one of two lighting tiers: one sun plus flat ambient light, or up to four directional lights at once. Lights that never move are better worked out once and kept (see [static lights](../methods/static-lights.md)). This page is for lights that move.

## What it looks like

Nothing is drawn by this header. It gives each vertex a brightness byte from 0 (dark) to 255 (full), and your code puts that byte into the vertex colour. A lit model is bright on the side that faces the light and falls off smoothly toward the far side.

## How to add it

1. **Pack the normals once, at load.** For each vertex's unit normal `n[3]`, call `ksma_normal_pack(n)`. It returns a `ksma_normal_t`, which is a `uint32_t`. Keep the array of words beside the vertex data. That is 4 bytes for each vertex.
2. **Pick one tier for the whole model.** Choose the tier once per model. Never choose it per vertex.
   - **One light (T1):** call `ksma_normal_lit1(out, words, count, light, ambient, sun)`. `out` holds one `uint8_t` for each vertex. `light` is a unit vector (length 1) that points toward the light.
   - **Up to four lights (T2):** build the light set once for the object with `ksma_normal_lights4_make(&L, lights, n)`. Here `lights` is an array of unit vectors, each a `float[3]`, and `n` is 0 to 4. Then call `ksma_normal_lit4(out4, words, count, &L)`. `out4` holds one `uint8_t[4]` for each vertex, and each of its four bytes is the lit amount for one light. Mix those bytes with each light's colour yourself. This call loads XMTRX (the SH-4's 4 by 4 matrix register), so load your own matrix again afterwards.
3. **When the light moves, call again.** For T1, pass the new `light` each frame. For T2, rebuild the light set with `ksma_normal_lights4_make` each frame, then call `ksma_normal_lit4`.
4. **Octahedral meshes (optional).** An octahedral normal stores a direction as two numbers, with no word needed. If the mesh already goes through `ksma_vertex20_unpack` (in `ksma_vertex.h`), its two floats `nu` and `nv` are an octahedral normal. `ksma_normal_oct_decode(nu, nv, n)` gives the unit vector.
5. **Read a word as a float normal (optional).** `ksma_normal_unpack(word, out)` gives the unit normal as three floats.

Header: [ksma_normal.h](../../third_party/kosmaths/include/kosmaths/ksma_normal.h). Genre guide: [Light and glow](../start-here/genre-light-and-glow.md). Picker: [what do you want](../start-here/what-do-you-want.md).

## Tiers

| Tier | What it does | Call |
|---|---|---|
| T0 | A brightness byte that was worked out in advance and is read through two small tables. No normal is used at run time. | the colour tables in `ksma_colour.h` |
| T1 | Ambient light plus one directional light | `ksma_normal_lit1` |
| T2 | Up to four directional lights, with one matrix transform for each vertex | `ksma_normal_lit4` |
| T3 | Specular and Fresnel (the shine that grows at a sharp angle) | not in this header |

## Settings

There are no `SH4DER_*` macros here. The settings are the arguments you pass, and the one constant the word fixes.

| Name | Value | What it does |
|---|---|---|
| `KSMA_NORMAL_MAX` | 511 | The largest component, and the scale of the word. A component is round(n x 511). |
| `ambient` | 0 .. 1 | The brightness a vertex gets when no light reaches it. |
| `sun` | 0 .. 1 | The brightness added at full strength, when the light hits the surface straight on. The total is clamped to 1. |
| `light` | unit vector | The direction from the surface toward the light. Pass it at unit length. |
| `n` in `ksma_normal_lights4_make` | 0 .. 4 | How many of the four lights are set. A light that is not set has a zero vector and gives byte 0. |

## Pitfalls

- **XMTRX is changed by T2.** `ksma_normal_lit4` loads its light matrix into XMTRX and leaves it there. Load your own matrix before you transform anything else. Of the routines on this page, only `ksma_normal_lit4` uses XMTRX. `ksma_normal_lit1`, `ksma_normal_unpack` and `ksma_normal_oct_decode` leave it alone.
- **Light vectors must be unit length.** The routines take the vectors as they are and do not check them.
- **The pack does not make normals unit length.** `ksma_normal_pack` clamps each component to -1 .. 1 and rounds it. Pass it unit normals.
- **The word's components run from -511 to 511.** The value -512 is never written.
- **One tier per model.** Do not mix T1 and T2 vertices in one model.
- **Lights that do not move are worked out once.** A light fixed at build time is worked out once and kept. See [static lights](../methods/static-lights.md).
- **Alignment.** Alignment means the memory address is a multiple of a given size. The word array must start on a multiple of 4 bytes. The byte outputs need no particular alignment beyond 1 byte, and each row of `lit4` output must start on a multiple of 4 bytes.
- **Check the match.** The T1 and T2 bytes come within one step on the 0 to 255 scale of the result a float normal gives. Test a new mesh against a float loop before you trust it.

## Variants

- **Plain-C references.** `ksma_normal_lit1_c` and `ksma_normal_lit4_c` are the reference routines that the SH-4 versions are checked against. They run on a host. The SH-4 routines match them within one step on the 0 to 255 scale, and usually exactly.
- **Float normal.** If the mesh has no word, keep the float normal and use the same light sum in your own loop.

## Related

- [Normal map [normalmap]](normalmap.md): relief on a flat surface, lit by a moving light, using blend passes.
- [Static lights](../methods/static-lights.md): what to do with a light that does not move.
- [Light and glow (genre guide)](../start-here/genre-light-and-glow.md) and [what do you want](../start-here/what-do-you-want.md).
- Header: [ksma_normal.h](../../third_party/kosmaths/include/kosmaths/ksma_normal.h). Host test: `third_party/kosmaths/tests/host/normal_test.c`.
