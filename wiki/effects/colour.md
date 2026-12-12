---
title: "Vertex Colour Tables"
tags: [effect, colour, routine, cache]
updated: 2026-12-06
sources: [include/sh4der_colour.h, third_party/kosmaths/include/ksma_colour.h, test/colour_test.c, demo/psm/test/psm_colour_test.c, wiki/reference.md "The colour helper"]
---
# Vertex Colour Tables

**What you will learn:** how to colour thousands of lit vertices each frame from two small tables, with the output written a whole cache line at a time.
**For:** a programmer who colours lots of ground vertices every frame from a shadow byte and a baked occlusion byte.

## What it is

Each ground corner has two numbers from 0 to 255: how open it is to the sky (its baked occlusion) and how much sun reaches it (its shadow). Its colour is one table's colour for the first number plus another table's colour for the second, each channel held at 255.

The trick is in the writing. The SH-4 (the Dreamcast's main processor; see the [glossary](../glossary.md)) keeps recently used memory in a cache, in lines of 32 bytes. It normally reads a piece of memory before it writes over it. This helper tells it "this whole 32-byte line is new" (an instruction called MOVCA), so it skips that read. The ground colours come out exactly the same as a plain loop.

**What it looks like:** nothing changes on screen. It is the same picture, made with less memory traffic.

## The two variants

| Variant | What it does | Output |
|---|---|---|
| **Ground** (`sh4der_colour_ground`, start here) | `out = lut_a[ao] + lut_s[lit]` from two 256-entry tables. | Bit for bit the plain table add. |
| **Model palette** (`sh4der_colour_pal_build`, `sh4der_colour_models`) | One 8-byte entry per palette colour (ambient and sun parts), and a run of model vertices coloured from a kind byte (which palette entry the vertex uses), an occlusion byte and a shadow byte. | Within 2 (out of 255) per channel of the same sum done in floating-point maths and rounded: not the same bytes as two tables. |

## Try this first

```c
static uint32_t lut_a[256], lut_s[256];               /* ARGB, made when the light changes */
static uint32_t col[NV] __attribute__((aligned(32)));

/* each frame, after the shadow bytes are made */
sh4der_colour_ground(col, ao, lit, lut_a, lut_s, NV);
```

Header: [include/sh4der_colour.h](../../include/sh4der_colour.h). It only passes the calls on to `ksma_colour.h` in KOSMOS Maths, the small maths library this project keeps in `third_party/kosmaths`.

## How to add it

### Ground

1. When the light changes, make the two tables of 256 ARGB colours: `lut_a` the ambient part for each occlusion byte, `lut_s` the sun part for each shadow byte.
2. Keep the output array on 32 bytes (`__attribute__((aligned(32)))`), so each group of 8 colours fills exactly one 32-byte cache line.
3. Each frame: `sh4der_colour_ground(out, ao, lit, lut_a, lut_s, n)`.
4. Send the colours to the graphics chip with the vertices.

`sh4der_colour_ground_c` is the plain-code version, with the same arguments, to check the fast one against. `sh4der_colour_rgb_add(a, b)` adds two colours one channel at a time, with each channel held at 255.

### Model palette

The palette is for a client whose models use many palette entries (many different base colours). The shadow demo does not use it and keeps its two tables.

1. When the light or the palette changes: `sh4der_colour_pal_build(pal, albedo, n, amb, sunc)` (`albedo` is `n` colours as float[3], `amb` and `sunc` the ambient and sun colours, all 0 to 1).
2. Each frame: `sh4der_colour_models(out, kind, ao, lit, pal, pal_n, n)`, where `kind[i]` picks the palette entry of vertex i.

`sh4der_colour_eval_one(&pal[k], a, d)` gives one vertex's colour.

## Settings

There are no tuning macros. The colour is `albedo x (ambient x a + sun x d)`. `albedo` is the material's base colour from the palette entry, `a` is the occlusion byte and `d` is the shadow byte (each read as 0 to 1).

Buffers you allocate: two tables of 256 x 4 B (1 KB each) for the ground form, or 8 B per palette entry (64 entries are 512 B).

## Pitfalls

- **Align the output on 32 bytes.** An output that is not aligned falls back to plain writes.
- **Do not copy the MOVCA trick into a loop that fills only part of a line.** MOVCA takes the whole line without reading it; the helper only uses it on lines it then fills completely, and writes the ends plainly.
- **The palette does not give the same bytes as two tables.** Do not swap one for the other where a test pins the bytes.
- **Rebuild the tables or the palette** whenever the ambient, the sun colour or the palette changes.

## See also

- [viewcull](viewcull.md): skip the ground cells the view cannot see.
- [shadow maps](psm.md): the sun shadow whose bytes feed `lit`.
- [aomesh](aomesh.md): the baked occlusion whose bytes feed `ao`.
- [Small world](../methods/small-world.md)
