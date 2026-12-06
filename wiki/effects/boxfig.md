---
title: "Block characters (boxfig)"
tags: [effect, boxfig, character, routine]
updated: 2026-12-06
sources: [include/sh4der_boxfig.h, test/boxfig_test.c, demo/skater/skater_scene.h, README.md "The boxfig effect"]
---
# Block characters (boxfig)

**What you will learn:** how to build a chunky cartoon character from boxes, pose it, and get vertices a light or a shadow can land on.
**For:** a programmer who wants a small character (a skater, a robot, a toy, a hen) with no artist's model.

## What it is

A character here is a list of boxes (parts). Each box hangs from a joint on an earlier box: the head on the neck, the forearm on the elbow. You say how far each joint is turned, and the code works out where every box is. Then it writes out a grid of points on each face, so a per-vertex light or shadow has something to land on, and the eight corners of each box for a shadow caster. A two-bone reach helper turns "put the foot here" into the hip and knee angles.

**What it looks like:** a blocky, toy-like figure with hard edges (every face keeps its own normal), lit and shadowed cleanly face by face.

## The parts

| Part | What it does | Call |
|---|---|---|
| **Pose** | One 4 x 4 matrix a part from the root matrix and three angles a part. | `sh4der_boxfig_pose` |
| **Face grid** | Positions and unit normals on every face of one part. | `sh4der_boxfig_emit` |
| **Caster** | The eight corners of a box, and the 12 triangles over them. | `sh4der_boxfig_corners`; the index table `sh4der_boxfig_tri` |
| **Reach** | The two angles of a two-bone limb (leg or arm) that put its end at a point. | `sh4der_boxfig_ik2` |

## Try this first

1. Fill an array of `sh4der_boxfig_part_t`, 20 to 24 parts for a whole character, with 1 or 2 cells a side (`div`).
2. Check it once: `sh4der_boxfig_ok(parts, n)`.
3. Each frame: `sh4der_boxfig_pose(parts, n, &root, rot, world);`
4. For each part i: `sh4der_boxfig_emit(&parts[i], &world[i], pos, nrm);` then light and draw each face grid two rows at a time as a strip.

Header: [include/sh4der_boxfig.h](../../include/sh4der_boxfig.h). Used by the skater scene (`demo/skater/`).

## How to add it

1. **Describe the parts.** Each `sh4der_boxfig_part_t` has:
   - `parent`: the index of an earlier part, or -1 for the root frame.
   - `pivot[3]`: the joint, in the parent's frame.
   - `centre[3]`: the box's middle measured from the pivot, in the part's own frame.
   - `half[3]`: half sizes (above 0).
   - `div[3]`: cells along x, y and z, 1 to `SH4DER_BOXFIG_DIV_MAX`. A face is a grid of (div + 1) x (div + 1) vertices.
   - `rgb`: the box's colour, 0xRRGGBB.
2. **Size your buffers.** `sh4der_boxfig_part_verts(&part)` gives one part's vertex count, `sh4der_boxfig_count(parts, n)` the whole figure's. `sh4der_boxfig_face_dims(&part, f, &cols, &rows)` gives face f's grid.
3. **Pose, each frame.** `sh4der_boxfig_pose(parts, n, &root, rot, world)`. `root` is the frame of parent -1 (a `sh4der_boxfig_mat_t`, which is `shz_mat4x4_t`); `rot[i]` is part i's three angles in radians (x, y, z about the part's own axes, so the matrix is parent x translate(pivot) x Rz x Ry x Rx); `rot` may be NULL for no turns. It returns 0 and writes nothing for a bad list. It leaves XMTRX changed: load your own matrix again after.
4. **Vertices.** `sh4der_boxfig_emit(&parts[i], &world[i], pos, nrm)` writes that part's world positions and unit normals and returns the count. Faces come in order 0 .. 5 (axis f >> 1, + side when f & 1), each rows then columns, the first row at the minus end.
5. **Shadow caster.** `sh4der_boxfig_corners(&parts[i], &world[i], corners)` gives eight corners (bit 0 + x, bit 1 + y, bit 2 + z); index them with the 12 triangles of `sh4der_boxfig_tri`.
6. **A leg or an arm.** `sh4der_boxfig_ik2(l1, l2, du, dv, bend, &a1, &a2)`: bone lengths, the target in the limb's plane (angle 0 points down, -v), `bend` +1 or -1 for which way the knee or elbow swings. `a1` is the first bone's angle, `a2` the second's relative to the first. It returns 1 when the target was in reach; otherwise the limb stretches or folds toward it. On a leg turned about the x axis (u = z, v = y) the joint's rotation is the angle with its sign turned.

## Settings

| Macro | Value | What it does |
|---|---|---|
| `SH4DER_BOXFIG_PARTS_MAX` | 32 | Most parts in one figure |
| `SH4DER_BOXFIG_DIV_MAX` | 4 | Most cells along a side of a box |

Start with 1 to 2 cells a side and 20 to 24 parts (the header's recommended start). A box of 2 x 2 x 2 cells is 54 vertices and 12 caster triangles.

## Pitfalls

- **A parent must come before its children** in the list, or `sh4der_boxfig_ok` fails and nothing is posed.
- **No scale in the root matrix.** The normals are the box's own axes through it, and stop being unit length under a scale.
- **A big face with one cell shows no shadow edge.** A shadow is worked out at the vertices; give a large face 2 or more cells.
- **XMTRX is changed by the pose.** Reload your camera matrix before you transform anything else.
- **Neighbouring faces repeat their edge vertices** on purpose (hard edges). Do not weld them.

## See also

- [Skateboard run](skate.md): poses a box skater as a function of time.
- [Shell fur](fur.md): fur on a mesh, such as a box character's hair.
- [Fur on a block animal](boxfur.md): boxes cut into furry cells.
- [Surfaces and materials](../start-here/genre-surfaces-and-materials.md), [What do you want to make?](../start-here/what-do-you-want.md)
