---
title: "Block characters [boxfig]: a figure built from boxes on a skeleton"
tags: [effect, boxfig, character, routine, prototype]
updated: 2026-11-30
sources: [include/sh4der_boxfig.h, test/boxfig_test.c, demo/skater/skater_scene.h, README.md "The boxfig effect", AGENTS.md "Files"]
---
# Block characters [boxfig]: a figure built from boxes on a skeleton

**What you will learn:** how to build a cartoon character from chunky boxes with no artist's model, how to pose it, and what is not yet known.
**For:** a programmer who wants a small, chunky character (a skater, a robot, a toy) that a per-vertex shadow reads cleanly.

> **In plain words.** A character here is a list of boxes. Each box hangs from a joint on another box: the head on the neck, the forearm on the elbow. You say how far each joint is turned, and the code works out where every box is. It then writes out a grid of points on each face, so a light or a shadow has something to land on. A shadow is worked out at the points, and one point on a huge face cannot show a shadow edge.

## Try this first

1. Fill an array of `sh4der_boxfig_part_t`: each box's parent (an earlier box, or -1 for the root), its joint, its middle and half sizes, its cells along each axis and its colour. Start with 1 or 2 cells a side (`SH4DER_BOXFIG_DIV_MAX` is 4) (ADVISED, NOT RUN).
2. Each frame call `sh4der_boxfig_pose` with the root matrix and three angles a part. It gives one matrix a part.
3. `sh4der_boxfig_emit` writes a part's positions and unit normals; `sh4der_boxfig_corners` its eight corners, and `sh4der_boxfig_tri` lists the 12 triangles of a shadow caster.
4. A leg or an arm: `sh4der_boxfig_ik2` gives the two joint angles that reach a point.

**NOT RUN on a console.** Header: [sh4der_boxfig.h](../../include/sh4der_boxfig.h). Used by `demo/skater/` (see [skate](skate.md) and [shell fur](fur.md)). Guide: [Surfaces and materials](../start-here/genre-surfaces-and-materials.md).

## What it does

- **Pose:** a part's matrix is its parent's, a move to its joint, then its turns (z, y, x). A parent must come before its children.
- **Vertices:** six faces, each a grid of points with its own normal, so edges are hard (a block look).
- **Reach:** the two-bone solve in a plane. Past the limb's length it stretches straight at the target.

## Cost

| Item | Cost | Status |
|---|---|---|
| Pose | one matrix product a part | ESTIMATE, counts |
| The skater's figure | 24 boxes, counted by `demo/skater/test/skater_scene_test.c` | FACT (host count) |
| Console time | none | NOT RUN |

## Recommended limits

- At most `SH4DER_BOXFIG_PARTS_MAX` (32) parts and `SH4DER_BOXFIG_DIV_MAX` (4) cells a side. `sh4der_boxfig_ok` checks a list.
- Root a turn and a move only, no scale: the normals stay unit length only while the matrix is rigid.
- Status ADVISED. To prove a size: the skater demo's frame time on a console at 1, 2 and 3 cells.

## Pitfalls

- A big box with one cell shows no shadow edge on its face: give a large face 2 or more cells.
- Joint angles are about each part's own axes, applied z, then y, then x.

## Related

- [Skateboard run [skate]](skate.md)
- [Shell fur [fur]](fur.md)
