---
title: "Block characters (boxfig)"
tags: [effect, boxfig, character, routine]
updated: 2026-12-06
sources: [include/sh4der_boxfig.h, test/boxfig_test.c, demo/skater/skater_scene.h, wiki/reference.md "The boxfig effect"]
---
# Block characters (boxfig)

**What you will learn:** how to build a chunky cartoon character out of boxes, pose it, and get vertices that light and shadow can land on.
**For:** a programmer who wants a small character (a skater, a robot, a toy, a hen) without an artist's model.

## What it is

A character here is a list of boxes, called parts. Each box hangs from a joint on a box earlier in the list: the head hangs from the neck, the forearm from the elbow. You say how far each joint is turned, and the code works out where every box ends up.

Then it gives you vertices to draw. It writes a grid of points on each face of each box, so lighting and shadows worked out per vertex have enough points to land on. It also gives the eight corners of each box, for drawing the character into a shadow (as a shadow caster). A small helper for two-bone limbs turns "put the foot here" into the hip and knee angles.

**What it looks like:** a blocky, toy-like figure with hard edges (every face keeps its own normal), lit and shadowed cleanly face by face.

## The parts of the routine

| Part | What it does | Call |
|---|---|---|
| **Pose** | One 4 x 4 matrix for each part, built from the root matrix and three angles per part. | `sh4der_boxfig_pose` |
| **Face grid** | Positions and unit normals on every face of one part. | `sh4der_boxfig_emit` |
| **Shadow caster** | The eight corners of a box, and the 12 triangles that cover them. | `sh4der_boxfig_corners`; the index table `sh4der_boxfig_tri` |
| **Reach** | The two angles of a two-bone limb (a leg or an arm) that put its end at a given point. | `sh4der_boxfig_ik2` |

## Try this first

1. Fill an array of `sh4der_boxfig_part_t`: 20 to 24 parts make a whole character. Give each box 1 or 2 cells along each side (`div`).
2. Check the list once: `sh4der_boxfig_ok(parts, n)`.
3. Every frame, pose it: `sh4der_boxfig_pose(parts, n, &root, rot, world);`
4. For each part i, get its vertices with `sh4der_boxfig_emit(&parts[i], &world[i], pos, nrm);`. Light them, then draw each face's grid two rows at a time as a triangle strip.

Header: [include/sh4der_boxfig.h](../../include/sh4der_boxfig.h). The skater scene (`demo/skater/`) uses it.

## How to add it

1. **Describe the parts.** Each `sh4der_boxfig_part_t` has:
   - `parent`: the index of an earlier part, or -1 to hang it from the root.
   - `pivot[3]`: where the joint is, in the parent's space.
   - `centre[3]`: the middle of the box, measured from the pivot, in the part's own space.
   - `half[3]`: half the box's size along each axis (each above 0).
   - `div[3]`: how many cells along x, y and z, from 1 to `SH4DER_BOXFIG_DIV_MAX`. A face is a grid of (div + 1) x (div + 1) vertices.
   - `rgb`: the box's colour, as 0xRRGGBB.
2. **Size your buffers.** `sh4der_boxfig_part_verts(&part)` gives the number of vertices in one part, and `sh4der_boxfig_count(parts, n)` the number in the whole figure. `sh4der_boxfig_face_dims(&part, f, &cols, &rows)` gives the grid size of face f.
3. **Pose it, every frame,** with `sh4der_boxfig_pose(parts, n, &root, rot, world)`.
   - `root` is the matrix that parts with parent -1 hang from. Its type, `sh4der_boxfig_mat_t`, is `shz_mat4x4_t`, the 4 x 4 matrix of SH4ZAM, the maths library this effect uses for its matrices.
   - `rot[i]` is part i's three angles in radians, turning about the part's own x, y and z axes. The part's matrix is parent x translate(pivot) x Rz x Ry x Rx. `rot` may be NULL if nothing is turned.
   - `world` receives one matrix per part.
   - It returns 0 and writes nothing if the list is bad.
   - It changes the SH-4 processor's matrix register (XMTRX, which SH4ZAM uses for every transform). Load your own matrix again afterwards.
4. **Get the vertices.** `sh4der_boxfig_emit(&parts[i], &world[i], pos, nrm)` writes that part's world positions and unit normals and returns how many it wrote. The faces come in order 0 to 5: face f lies across axis f >> 1, on the plus side when f & 1 is set. Each face is written row by row, starting with the row at the minus end.
5. **Draw a shadow.** `sh4der_boxfig_corners(&parts[i], &world[i], corners)` gives the box's eight corners: in corner number c, bit 0 set means + x, bit 1 + y and bit 2 + z. Index them with the 12 triangles in `sh4der_boxfig_tri`.
6. **Place a leg or an arm.** `sh4der_boxfig_ik2(l1, l2, du, dv, bend, &a1, &a2)`:
   - `l1` and `l2` are the two bone lengths.
   - (`du`, `dv`) is the target point in the limb's own plane. Angle 0 points down, along -v.
   - `bend` is +1 or -1 and picks which way the knee or elbow bends.
   - `a1` is the first bone's angle, and `a2` the second bone's angle relative to the first.
   - It returns 1 when the target was in reach. Otherwise the limb stretches out or folds up as far as it can toward the target.
   - The limb's plane has two axes, u (the direction a positive angle turns toward) and v (up). For a leg that swings about the x axis, u is the world's z axis and v its y axis. Then the joint's rotation about +x is the returned angle with its sign flipped: use -a1 for the first joint and -a2 for the second.

## Settings

| Macro | Value | What it does |
|---|---|---|
| `SH4DER_BOXFIG_PARTS_MAX` | 32 | Most parts in one figure |
| `SH4DER_BOXFIG_DIV_MAX` | 4 | Most cells along one side of a box |

Start with 1 to 2 cells along each side and 20 to 24 parts (the header's recommended start). A box of 2 x 2 x 2 cells has 54 vertices and 12 shadow-caster triangles.

## Pitfalls

- **A parent must come before its children** in the list. Otherwise `sh4der_boxfig_ok` fails and nothing is posed.
- **No scaling in the root matrix.** The normals are the box's own axes carried through the matrix, and a scale makes them stop being unit length.
- **A big face with only one cell shows no shadow edge.** Shadows are worked out at the vertices, so give a large face 2 or more cells.
- **Posing changes the matrix register (XMTRX).** Load your camera matrix again before you transform anything else.
- **Neighbouring faces repeat their edge vertices** on purpose, to keep the edges hard. Do not merge them.

## See also

- [Skateboard run](skate.md): poses a box skater as a function of time.
- [Shell fur](fur.md): fur on a mesh, such as a box character's hair.
- [Fur on a block animal](boxfur.md): boxes cut into furry cells.
- [Glossary](../glossary.md)
- [Surfaces and materials](../start-here/genre-surfaces-and-materials.md), [What do you want to make?](../start-here/what-do-you-want.md)
