---
title: "Fur on a block animal (boxfur)"
tags: [effect, boxfur, fur, character, routine]
updated: 2026-12-06
sources: [include/sh4der_boxfur.h, include/sh4der_critter.h, include/sh4der_fur.h, test/boxfur_test.c, demo/fur/catmouse.c, README.md "The boxfur effect"]
---
# Fur on a block animal (boxfur)

**What you will learn:** how to build a furry animal from boxes, colour its patches, and send its fur shells.
**For:** a programmer who wants a small furry pet or creature with no modelled mesh.

## What it is

The animal is a handful of boxes: a body, a head, legs, a tail. Each box face is cut into small square cells, and every cell has its own four vertices and its own colour, so a calico cat is patches of black, orange and white. The normals are rounded off like a pillow's, so the fur stands out softly while the shape stays blocky. The fur itself is a stack of see-through copies of the skin pushed outward (shells, from [shell fur](fur.md)). Bare parts (a nose, eyes, a mouse's tail) get no fur.

Two ready animals come with it in `sh4der_critter.h`: a calico cat and a brown mouse, posed from the [chase](chase.md) helper.

**What it looks like:** a chunky toy cat with soft, patchy fur that droops a little under gravity, and a pink-eared mouse.

## The variants

| Variant | What it does |
|---|---|
| **Ready animals** | `sh4der_critter_cat_build` / `_mouse_build` make the cat and the mouse; `sh4der_critter_cat_pose` / `_mouse_pose` pose them. |
| **Your own animal** | `sh4der_boxfur_add` one box at a time, with your own pose matrices. |
| **Painters** | `SH4DER_BOXFUR_FLAT` (one colour), `SH4DER_BOXFUR_CALICO` (black, orange, white patches), `SH4DER_BOXFUR_PATCHY` (one colour with patches lighter and darker by `spread`). |

## Try this first

1. At load: `sh4der_boxfur_init(&cat.fur);`, then `sh4der_critter_cat_build(&cat.fur, seed);` (the seed changes the patches). Make the hair texture: a `uint16_t` array of 64 x 64 texels, filled with `sh4der_fur_texture(texels, 64 * 64, seed, cover)` (the cat demo uses seed 3 and cover 38; `cover` is the share of texels that are hairs, 0 to 100). Make a `sh4der_fur_params_t` with `sh4der_fur_init(&params)`, then set `length`, `sway`, `ambient`, `root` and `shells` for the animal (`sh4der_fur_init` gives 16 shells, length 0.25, sway 0.05, ambient 0.3, root 1). The cat demo uses length 0.0175 and sway 0.006, the mouse 0.010 and 0.003 (metres); the 0.25 is the fur header's generic start, far longer than either animal.
2. Each frame: get the chase state with `sh4der_chase_at(&chase, t, &cat_state, &mouse_state);` (`sh4der_chase_t` set up with `sh4der_chase_default` and `sh4der_chase_init`, from `sh4der_chase.h`; the cat's state is a `sh4der_chase_cat_t`), then `sh4der_critter_cat_pose(&cat_state, pose);` and pick the shell count with `sh4der_boxfur_lod(dist, 1.6f, 5.0f, 6, 12)` (the cat demo's values: 12 shells far, 6 close).
3. Draw the skin and bare parts opaque, then each shell on the translucent list, every cell in one batch.

Headers: [include/sh4der_boxfur.h](../../include/sh4der_boxfur.h), [include/sh4der_critter.h](../../include/sh4der_critter.h). Scene: `demo/fur/catmouse.c`.

## How to add it

1. **Build (at load).**
   - Ready animal: `sh4der_boxfur_init(&a)`, then `sh4der_critter_cat_build(&a, seed)` or `sh4der_critter_mouse_build(&a, seed)`.
   - Your own: `sh4der_boxfur_init(&a)`, then for each box `sh4der_boxfur_add(&a, lo, hi, origin, cell, round, density, furry, &paint)`:
     - `lo`, `hi`: the box's corners in the part's own space; `origin`: where that space sits in the rest pose (the painter reads it).
     - `cell`: cell size in metres (about 0.12 for a cat-sized part, 0.08 for a mouse-sized one). For a bare part pass a large `cell`: one cell a face.
     - `round` 0 to 1: how pillow-like the normals are (start at 1).
     - `density`: hair texture tiles a metre (start at 5).
     - `furry` 1 or 0, and a `sh4der_boxfur_paint_t` (`kind`, `seed`, `rgb`, `spread`).
     - It returns the part's number, or -1 (no room, a bad box, or a furry part after a bare one).
   - `sh4der_boxfur_idx(idx, a.cells)` fills the strip indices (every cell its own strip of 4).
2. **Light (each frame, per part).** `sh4der_boxfur_light_local(&pose[p], light, ll)` brings the light into the part's space; `sh4der_boxfur_light(&a, a.vert0[p], a.vert0[p + 1] - a.vert0[p], ll, ambient, grey)` writes a grey a vertex.
3. **Each shell.** `sh4der_fur_shell(&shell, &params, i)`. Then for each part:
   - `sh4der_boxfur_strands(&a, first, count, shell.puff, &rec[0].x, 8)` writes x, y, z into 32-byte records (stride in floats).
   - `sh4der_boxfur_argbs(&a, first, count, &shell, grey, &rec[0].argb, 8)` writes the colours (stride in 32-bit words).
   - Load camera x the droop (`sh4der_fur_droop(&shell, gravity)` as a translation) x the part's pose into XMTRX and project the part's records.
4. **Send.** Skin (shell 0) and bare parts on the opaque list, then each shell on the translucent list: `pvr_prim` the header, `sq = sh4der_sqsend_begin(); sq = sh4der_sqsend_model_batch(sq, screen, idx, a.cells, 4); sh4der_sqsend_end(sq);` On shells, send only the furry cells (`a.furry_cells`, which come first). Set each record's command word first: `PVR_CMD_VERTEX_EOL` where `SH4DER_BOXFUR_EOL(index)` is true, `PVR_CMD_VERTEX` for the others (never 0). Or build with `-DKSMA_SQSEND_STAMP=1` and the sender writes the word itself.
5. **Fewer shells close up.** `sh4der_boxfur_lod(dist, near_d, far_d, min_shells, max_shells)` gives the count (at least 2).

## Settings

| Macro | Value | What it does |
|---|---|---|
| `SH4DER_BOXFUR_PARTS_MAX` | 24 | Most parts in one animal |
| `SH4DER_BOXFUR_CELLS_MAX` | 192 | Most cells in one animal (4 vertices each) |
| `SH4DER_BOXFUR_REACH_MAX` | 2.0 | Longest strand, in puffs |

The cat has 15 parts (`SH4DER_CRITTER_CAT_PARTS`, the first 12 furry), the mouse 14 (`SH4DER_CRITTER_MOUSE_PARTS`, the first 6 furry). A `sh4der_boxfur_t` is about 29 KB.

## Pitfalls

- **Furry parts first, bare parts after.** A furry part added after a bare one is refused.
- **No scale in a pose.** The normals and the puff assume a rigid matrix.
- **The poses change XMTRX.** Reload your matrix after `sh4der_critter_*_pose`.
- **Strides differ:** `sh4der_boxfur_strands` counts in floats, `sh4der_boxfur_argbs` in 32-bit words; both 8 for a 32-byte record.
- **Close-ups fill the screen.** Each shell is a full pass over the furry cells; lower the count with `sh4der_boxfur_lod`.
- **Static light:** with a light that never moves, only the pose changes the grey, so the light is one dot a part and one a vertex.

## See also

- [Shell fur](fur.md): the shells, hair texture and colours.
- [Chase](chase.md): the cat-and-mouse motion and cameras.
- [Block characters](boxfig.md): boxes on a skeleton without fur.
- [Surfaces and materials](../start-here/genre-surfaces-and-materials.md), [What do you want to make?](../start-here/what-do-you-want.md)
