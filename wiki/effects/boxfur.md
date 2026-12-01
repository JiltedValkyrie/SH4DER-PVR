---
title: "Fur on a block animal [boxfur]: a cat and a mouse made of boxes"
tags: [effect, boxfur, fur, character, routine, prototype]
updated: 2026-11-30
sources: [include/sh4der_boxfur.h, include/sh4der_critter.h, test/boxfur_test.c, demo/fur/catmouse.c, README.md "The boxfur effect", AGENTS.md "Files"]
---
# Fur on a block animal [boxfur]: a cat and a mouse made of boxes

**What you will learn:** how a furry animal is built from boxes, how its patches get their colours, how the shells are sent, and what is not yet known.
**For:** a programmer who wants a small furry animal with no modelled mesh.

> **In plain words.** The animal is a handful of boxes: a body, a head, legs, a tail. Each box face is cut into square cells, and each cell is its own little patch that can have its own colour, so a calico cat is patches of black, orange and white. The corners are rounded off only in the lighting, so the fur looks like a soft pillow while the shape stays blocky. The fur is the usual stack of copies ([fur](fur.md)); the eyes and the nose are not part of it and stay bare.

## Try this first

What it is for: a cat and a mouse chasing each other in a room ([chase](chase.md)).

1. Build with `sh4der_critter_cat_build(&a, seed)` and `sh4der_critter_mouse_build(&a, seed)` (include/sh4der_critter.h). The cat has 148 furry cells, the mouse 56; the seed changes the patches.
2. Each frame pose the parts with `sh4der_critter_cat_pose` and `_mouse_pose` from the chase's state.
3. The shells: the demo uses 12 for the cat and 10 for the mouse far away, and 6 and 8 for a close-up, on a 64 x 64 hair texture (`sh4der_fur_texture`, cover 38). ADVISED, NOT RUN on a console.
4. Draw the skins opaque, then each shell on the translucent list through the sender, one strip of four vertices a cell (`SH4DER_BOXFUR_EOL`); then the bare parts opaque.

**NOT RUN on a console.** Header: [sh4der_boxfur.h](../../include/sh4der_boxfur.h), [sh4der_critter.h](../../include/sh4der_critter.h). Scene: `demo/fur/catmouse.c`. Guide: [Surfaces and materials](../start-here/genre-surfaces-and-materials.md) and [what do you want](../start-here/what-do-you-want.md).

## Cost

| Item | Cost | Status |
|---|---|---|
| Triangles a shell | cat 296, mouse 112 | FACT (host test) |
| RAM an animal | about 28.5 KB of cells and vertices, two 24.5 KB sets of records | FACT (the arrays' sizes) |
| PVR | one pass of every furry cell a shell; a close-up fills more of the screen | not measured, OPEN |

## Tuning

| Macro | Default | Meaning |
|---|---|---|
| `SH4DER_BOXFUR_PARTS_MAX` | 24 | Most parts in one animal |
| `SH4DER_BOXFUR_CELLS_MAX` | 192 | Most cells in one animal |
| `SH4DER_BOXFUR_REACH_MAX` | 2.0 | Most a strand reaches, as times the puff |
