---
title: "Ground colours (colour)"
tags: [effect, colour, routine, cache]
updated: 2026-12-06
sources: [include/sh4der_colour.h, third_party/kosmaths/include/kosmaths/ksma_colour.h, test/colour_test.c, demo/psm/test/psm_colour_test.c, README.md "The colour helper"]
---
# Ground colours (colour)

**What you will learn:** how to colour thousands of lit vertices a frame from two small tables, with the output written a whole cache line at a time.
**For:** a programmer who colours lots of ground vertices every frame from a shadow byte and a baked occlusion byte.

## What it is

Each ground corner has two numbers from 0 to 255: how open it is to the sky (its baked occlusion) and how much sun reaches it (its shadow). Its colour is one table's colour for the first number plus another table's colour for the second, each channel held at 255.

The trick is in the writing. The SH-4 normally reads a piece of memory before it writes over it. This helper tells it "this whole 32-byte line is new" (an instruction called MOVCA), so it skips that read. The ground colours come out exactly the same as a plain loop.

**What it looks like:** nothing changes on screen. It is the same picture, made with less memory traffic.

## The two variants

| Variant | What it does | Output |
|---|---|---|
| **Ground** (`sh4der_colour_ground`, start here) | `out = lut_a[ao] + lut_s[lit]` from two 256-entry tables. | Bit for bit the plain table add. |
| **Model palette** (`sh4der_colour_pal_build`, `sh4der_colour_models`) | One 8-byte entry a palette colour (ambient and sun parts), and a run of model vertices coloured from a kind byte, an occlusion byte and a shadow byte. | Within 2 of 255 a channel of the float form: not the same bytes as two tables. |

## Try this first

```c
static uint32_t lut_a[256], lut_s[256];               /* ARGB, made when the light changes */
static uint32_t col[NV] __attribute__((aligned(32)));

/* each frame, after the shadow bytes are made */
sh4der_colour_ground(col, ao, lit, lut_a, lut_s, NV);
```

Header: [include/sh4der_colour.h](../../include/sh4der_colour.h) (a thin forward to KOSMOS Maths's `ksma_colour.h`).

## How to add it

### Ground

1. When the light changes, make the two tables of 256 ARGB colours: `lut_a` the ambient part for each occlusion byte, `lut_s` the sun part for each shadow byte.
2. Keep the output array on 32 bytes (`__attribute__((aligned(32)))`), so each 8 colours fill one cache line.
3. Each frame: `sh4der_colour_ground(out, ao, lit, lut_a, lut_s, n)`.
4. Send the colours with the vertices.

`sh4der_colour_ground_c` is the plain-C reference with the same arguments; `sh4der_colour_rgb_add(a, b)` adds two colours a channel at a time, held at 255.

### Model palette

The shadow demo tried this for its models and dropped it, keeping two tables. Use it only for a client with many palette entries.

1. When the light or the palette changes: `sh4der_colour_pal_build(pal, albedo, n, amb, sunc)` (`albedo` is `n` colours as float[3], `amb` and `sunc` the ambient and sun colours, all 0 to 1).
2. Each frame: `sh4der_colour_models(out, kind, ao, lit, pal, pal_n, n)`, where `kind[i]` picks the palette entry of vertex i.

`sh4der_colour_eval_one(&pal[k], a, d)` gives one vertex's colour.

## Settings

There are no tuning macros. The colour is `albedo x (ambient x a + sun x d)` with a and d the two bytes.

Buffers you allocate: two tables of 256 x 4 B (1 KB each) for the ground form, or 8 B a palette entry (64 entries are 512 B).

## Pitfalls

- **Align the output on 32 bytes.** An output that is not aligned falls back to plain writes.
- **Do not copy the MOVCA trick into a loop that fills only part of a line.** MOVCA takes the whole line without reading it; the helper only uses it on lines it then fills completely, and writes the ends plainly.
- **The palette does not give the same bytes as two tables.** Do not swap one for the other where a test pins the bytes.
- **Rebuild the tables or the palette** whenever the ambient, the sun colour or the palette changes.

## See also

- [viewcull](viewcull.md): skip the ground cells the view cannot see.
- [psm](psm.md): the sun shadow whose bytes feed `lit`.
- [aomesh](aomesh.md): the baked occlusion whose bytes feed `ao`.
- [Small world](../methods/small-world.md)
