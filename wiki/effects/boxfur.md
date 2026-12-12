---
title: "Fur on a block animal (boxfur)"
tags: [effect, boxfur, fur, character, routine]
updated: 2026-12-06
sources: [include/sh4der_boxfur.h, include/sh4der_critter.h, include/sh4der_fur.h, test/boxfur_test.c, demo/fur/catmouse.c, wiki/reference.md "The boxfur effect"]
---
# Fur on a block animal (boxfur)

**What you will learn:** how to build a furry animal from boxes, colour its patches, and draw its layers of fur.
**For:** a programmer who wants a small furry pet or creature without a modelled mesh.

## What it is

The animal is a handful of boxes: a body, a head, legs, a tail. Each face of each box is cut into small square cells. Every cell has its own four vertices and its own colour, so a calico cat can be patches of black, orange and white. The normals are rounded off like a pillow's, so the fur stands out softly while the shape stays blocky.

The fur itself is a stack of see-through copies of the skin, each pushed a little further outward. These copies are called shells and come from [shell fur](fur.md). Bare parts (a nose, eyes, a mouse's tail) get no shells.

Two ready-made animals come with it, in `sh4der_critter.h`: a calico cat and a brown mouse, posed by the [chase](chase.md) helper.

**What it looks like:** a chunky toy cat with soft, patchy fur that droops a little under gravity, and a pink-eared mouse.

## The variants

| Variant | What it does |
|---|---|
| **Ready-made animals** | `sh4der_critter_cat_build` / `_mouse_build` make the cat and the mouse; `sh4der_critter_cat_pose` / `_mouse_pose` pose them. |
| **Your own animal** | Add one box at a time with `sh4der_boxfur_add`, and pose the parts with your own matrices. |
| **Colour patterns** | `SH4DER_BOXFUR_FLAT` (one colour), `SH4DER_BOXFUR_CALICO` (black, orange and white patches), `SH4DER_BOXFUR_PATCHY` (one colour with patches lighter and darker by `spread`). |

## Try this first

1. At load:
   - Build the cat: `sh4der_boxfur_init(&cat.fur);`, then `sh4der_critter_cat_build(&cat.fur, seed);`. A different seed gives different patches.
   - Make the hair texture: a `uint16_t` array of 64 x 64 texels, filled with `sh4der_fur_texture(texels, 64 * 64, seed, cover)`. `cover` is the share of texels that are hairs, from 0 to 100. For the hair texture, the cat demo uses seed 3 and cover 38.
   - Make a `sh4der_fur_params_t` with `sh4der_fur_init(&params)`. That gives 16 shells, length 0.25, sway 0.05, ambient 0.3 and root 1. Then set these fields for your animal: `length` (how long the hairs are), `sway` (how hard gravity pulls the hair tips down: the pull is sway x gravity x the shell's height cubed), `ambient` (how bright a hair is on the side facing away from the lamp, 0 to 1), `root` (how bright the hair is at the skin compared with the tips, 0 to 1: 1 is even, lower darkens the roots) and `shells` (how many layers of fur are drawn). The cat demo uses length 0.0175 and sway 0.006, and the mouse 0.010 and 0.003 (in metres). The default length of 0.25 is the fur module's general starting point and is far longer than either animal needs.
2. Every frame:
   - Get where the cat and mouse are with `sh4der_chase_at(&chase, t, &cat_state, &mouse_state);`. The `sh4der_chase_t` is set up with `sh4der_chase_default` and `sh4der_chase_init` from `sh4der_chase.h`, and the cat's state is a `sh4der_chase_cat_t`.
   - Pose the cat: `sh4der_critter_cat_pose(&cat_state, pose);`.
   - Pick how many shells to draw: `sh4der_boxfur_lod(dist, 1.6f, 5.0f, 6, 12)` (the cat demo's values: 6 shells close up, 12 far away).
3. Draw the skin and the bare parts as solid (opaque), then each shell as see-through (translucent), sending every cell of a shell in one batch.

Headers: [include/sh4der_boxfur.h](../../include/sh4der_boxfur.h), [include/sh4der_critter.h](../../include/sh4der_critter.h). Scene: `demo/fur/catmouse.c`.

## How to add it

1. **Build the animal, at load.**
   - A ready-made animal: `sh4der_boxfur_init(&a)`, then `sh4der_critter_cat_build(&a, seed)` or `sh4der_critter_mouse_build(&a, seed)`.
   - Your own: `sh4der_boxfur_init(&a)`, then for each box `sh4der_boxfur_add(&a, lo, hi, origin, cell, round, density, furry, &paint)`:
     - `lo`, `hi`: the box's corners in the part's own space. `origin`: where that space sits when the animal stands in its rest pose (the colour pattern reads it).
     - `cell`: cell size in metres (about 0.12 for a cat-sized part, 0.08 for a mouse-sized one). For a bare part, pass a large `cell` so each face is a single cell.
     - `round`, 0 to 1: how pillow-like the normals are (start at 1).
     - `density`: how many times the hair texture repeats per metre (start at 5).
     - `furry`: 1 or 0. Then a `sh4der_boxfur_paint_t` for the colour pattern (`kind`, `seed`, `rgb`, `spread`).
     - It returns the part's number, or -1 if there is no room, the box is bad, or a furry part comes after a bare one.
   - `sh4der_boxfur_idx(idx, a.cells)` fills in the strip indices (every cell is its own strip of 4 vertices).
2. **Light it, every frame, for each part.** `sh4der_boxfur_light_local(&pose[p], light, ll)` turns the light direction into the part's own space. Then `sh4der_boxfur_light(&a, a.vert0[p], a.vert0[p + 1] - a.vert0[p], ll, ambient, grey)` writes a grey light level for each vertex.
3. **Build each shell.** Call `sh4der_fur_shell(&shell, &params, i)` for shell i. Then for each part:
   - `sh4der_boxfur_strands(&a, first, count, shell.puff, &rec[0].x, 8)` writes x, y and z into 32-byte vertex records. The stride (the step from one record to the next) is counted in floats.
   - `sh4der_boxfur_argbs(&a, first, count, &shell, grey, &rec[0].argb, 8)` writes the colours. Here the stride is counted in 32-bit words.
   - Load camera x droop x the part's pose into the SH-4 processor's matrix register (XMTRX, which SH4ZAM, the maths library this project uses for every vector and matrix step, uses for transforms), and project the part's records to the screen. The droop is `sh4der_fur_droop(&shell, gravity)`, used as a translation; it is how far gravity pulls this shell down.
4. **Send it to the graphics chip.** The skin (shell 0) and the bare parts go in the opaque display list. Then each shell goes in the translucent list (the [glossary](../glossary.md#drawing) explains display lists):
   - Send the shell's polygon header (the block that tells the graphics chip how to draw the triangles that follow) with `pvr_prim`.
   - Then send the cells through the store queues (the SH-4's fast write buffers): `sq = sh4der_sqsend_begin(); sq = sh4der_sqsend_model_batch(sq, screen, idx, a.cells, 4); sh4der_sqsend_end(sq);`
   - On shells, send only the furry cells (`a.furry_cells`; they come first).
   - Before sending, set each record's command word: `PVR_CMD_VERTEX_EOL` where `SH4DER_BOXFUR_EOL(index)` is true (the last vertex of a strip), and `PVR_CMD_VERTEX` for the others. Never leave it 0. Or build with `-DKSMA_SQSEND_STAMP=1`, and the sender writes the word itself.
5. **Draw fewer shells close up.** `sh4der_boxfur_lod(dist, near_d, far_d, min_shells, max_shells)` gives the shell count for a distance (at least 2).

## Settings

| Macro | Value | What it does |
|---|---|---|
| `SH4DER_BOXFUR_PARTS_MAX` | 24 | Most parts in one animal |
| `SH4DER_BOXFUR_CELLS_MAX` | 192 | Most cells in one animal (4 vertices each) |
| `SH4DER_BOXFUR_REACH_MAX` | 2.0 | Longest strand, in puffs (one puff is how far one shell is pushed out) |

The cat has 15 parts (`SH4DER_CRITTER_CAT_PARTS`; the first 12 are furry), and the mouse 14 (`SH4DER_CRITTER_MOUSE_PARTS`; the first 6 are furry). A `sh4der_boxfur_t` takes about 29 KB.

## Pitfalls

- **Add the furry parts first and the bare parts after.** A furry part added after a bare one is refused.
- **No scaling in a pose.** The normals and the puff assume a matrix that only turns and moves.
- **Posing changes the matrix register (XMTRX).** Load your own matrix again after `sh4der_critter_*_pose`.
- **The two strides are counted differently:** `sh4der_boxfur_strands` counts in floats and `sh4der_boxfur_argbs` in 32-bit words. Both are 8 for a 32-byte record.
- **Close-ups fill the screen.** Each shell draws over all the furry cells again, so lower the shell count with `sh4der_boxfur_lod`.
- **With a light that never moves,** only the pose changes the grey levels, so lighting costs one dot product per part and one per vertex.

## See also

- [Shell fur](fur.md): the shells, the hair texture and the colours.
- [Chase](chase.md): the cat-and-mouse motion and cameras.
- [Block characters](boxfig.md): boxes on a skeleton, without fur.
- [Glossary](../glossary.md)
- [Surfaces and materials](../start-here/genre-surfaces-and-materials.md), [What do you want to make?](../start-here/what-do-you-want.md)
