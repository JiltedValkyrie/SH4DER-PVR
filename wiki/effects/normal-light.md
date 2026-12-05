---
title: "Packed normals and tiered vertex light [normal]: a normal in one word, one light or four per vertex"
tags: [effect, light, routine, prototype, kosmaths]
updated: 2026-12-04
sources: [third_party/kosmaths/include/kosmaths/ksma_normal.h, third_party/kosmaths/tests/host/normal_test.c, third_party/kosmaths/include/kosmaths/ksma_vertex.h]
---
# Packed normals and tiered vertex light [normal]: a normal in one word, one light or four per vertex

**What you will learn:** how a vertex's surface direction (its normal) fits in 4 bytes instead of 12, how a light is worked out from it, and how to pick between one light and four.
**For:** a programmer who lights a model's vertices every frame.

> **In plain words.** To light a vertex you need which way its surface faces. Stored as three decimal numbers that is 12 bytes. Here it is one 32-bit number, 10 bits for each of the three directions, which is as accurate as the eye needs: the light it gives is never more than one step (of 255) off the exact one. You choose one of two lights per model: one sun plus ambient light, or up to four lights at once. Lights that never move are better worked out once and kept (wiki/methods/static-lights.md); this is for lights that move.

## Try this first

1. Make the word once, at load: `ksma_normal_pack(n)` for each unit normal. Keep an array of them next to the vertices.
2. One light: `ksma_normal_lit1(out, words, count, light, ambient, sun)`; `light` is a unit vector toward the light, `ambient` and `sun` 0 .. 1, `out` a byte a vertex (0 .. 255) for the vertex colour. A good starting pair is ambient 0.30 and sun 0.70 (an invented example, not a measured setting).
3. Four lights: `ksma_normal_lights4_make(&L, lights, n)` once for the object's light set, then `ksma_normal_lit4(out4, words, count, &L)`: four bytes a vertex, one a light. You mix them with your lights' colours. It uses XMTRX, so load your own matrix afterwards.
4. If your mesh already goes through `ksma_vertex20_unpack`, its two 16-bit normal numbers are an octahedral normal: `ksma_normal_oct_decode(nu, nv, n)` gives the unit vector (about 0.004 degrees off), so you do not need the word.

Header: [ksma_normal.h](../../third_party/kosmaths/include/kosmaths/ksma_normal.h). Genre guide: [Light and glow](../start-here/genre-light-and-glow.md); picker: [what do you want](../start-here/what-do-you-want.md).

## Which tier

| Tier | What it does | In this header |
|---|---|---|
| T0 | a baked byte through two small tables, no normal at run time | `ksma_colour.h` (the colour tables) |
| T1 | ambient + one directional light | `ksma_normal_lit1` |
| T2 | up to four directional lights, one FTRV a vertex | `ksma_normal_lit4` |
| T3 | specular and Fresnel | not built: Gouraud specular on a coarse mesh is not yet checked |

The tier is chosen per model, not per vertex.

## Evidence

- Host test `third_party/kosmaths/tests/host/normal_test.c` (strict and fast-math builds): a packed normal is within sqrt(3) / 1022 = 0.0017 of the original; every lit byte of T1 and T2 is within 1 of the byte the float normal gives; the SH4ZAM and FTRV forms are within 1 of the plain-C references; an unused T2 light gives 0; the octahedral decode of 16-bit components is within 0.004 degrees. The header also compiles for the SH-4 at -O2 and -O3, strict and fast-math, with no warning.
- Speed: MEASURED on one console, one run (SH4-092, 2026-12-01, a floor, best of 80 runs). One light from packed normals is slower than the float loop (224 / 232 ns a vertex against 170 / 193, warm / cold). Four lights from packed normals are 1.6 to 1.8 times faster than four float passes (380 / 395 against 613 / 709). Which mesh each figure belongs to is still to be filled in from the result pages. The hero's light is 0.40 ms a frame for 1,465 vertices (SH4-079, MEASURED).
- Console: run once as a speed test (SH4-092); the tiers have not run in a demo.
