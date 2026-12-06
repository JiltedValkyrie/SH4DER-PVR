---
title: "Ray against a triangle [raytri]: one kernel for bakes and picks"
tags: [effect, routine, ray, triangle, bake, ao]
updated: 2026-12-06
sources: [include/sh4der_raytri.h, test/raytri_test.c, include/sh4der_aomesh.h, demo/psm/bench/ray_kernels.h, README.md "The raytri effect", AGENTS.md]
---
# Ray against a triangle [raytri]: one kernel for bakes and picks

**What you will learn:** what it means to ask whether a ray hits a triangle, the arithmetic the header uses to answer it, which of its three calls to use, and what it cannot promise.
**For:** a programmer who casts rays at triangles (a bake, a shadow test, a mouse pick) and wants the same answer everywhere, with no divide where none is needed.

> **In plain words.** Picture a torch beam aimed in one direction at a sheet of card floating in the air. Does the beam hit the card, and if it does, how far along the beam did it land? This header is the sum that answers that for one beam and one sheet. It works out a few numbers, checks each one against a simple rule, and only then does the one division needed for a distance. The mesh bake and the ray bench call this one copy, so they agree; the host bake tool keeps its own arithmetic.

## What it looks like

Nothing on screen. It is a routine: a bake or a test calls it, and the caller decides what to do with a hit. There are no tuning macros, so there is nothing to set.

## How to add it

The header is `include/sh4der_raytri.h`. It includes `sh4der_core.h`, so SH4ZAM must be linked as for every other header here.

1. **Test one ray against one triangle, with its numbers kept.** Give the ray's origin `o` and direction `d`, the triangle's corner `a`, and the two edges from that corner, `e1` (= b - a) and `e2` (= c - a). Keep the result in a `sh4der_raytri_num_t`:

       sh4der_raytri_num_t n;
       if (sh4der_raytri_num(o, d, a, e1, e2, &n)) {
           /* n is valid: a hit still needs one of the two calls below */
       }

   It returns 0 when the ray runs (nearly) parallel to the triangle's plane, or lands outside it. It returns 1 and fills `n` otherwise.
2. **Ask whether it hits, with no divide.** `sh4der_raytri_hit(&n, eps)` returns 1 when the ray meets the triangle further than `eps` along it, from either face, at any distance.
3. **Ask how far it hits, with one divide.** `uint32_t recips = 0;` then `float t = sh4der_raytri_t(&n, reach, &recips);` returns the distance `t` when it is above 1e-4 and below `reach`, and -1 otherwise. It counts the one reciprocal in `recips`, so `recips` must not be NULL.
4. **Many rays in one direction, over many triangles.** Prepare each triangle once for the direction with `sh4der_raytri_dir_prep(&p, a, e1, e2, d);`, then test each ray with `sh4der_raytri_dir_hit(&p, o, eps);`. The distance `eps` is in units of the ray's `d`. A triangle edge-on to `d` has `p.ok == 0` and never hits.

Every call takes the caller's own vectors (`float[3]`). Nothing is allocated.

## What it does

It works from the triangle's corner and two edges:

1. The determinant `det = e1 . (d x e2)` is the first test. When `det` is within 1e-9 of zero, the ray is parallel to the plane and is refused.
2. When `det` is negative, the sign is taken off once: `det`, and the numbers after it, are each negated. A negate is exact, so this is the same test as a two-sided form would give.
3. Two edge numbers, `un` and `vn`, are compared with `det`. A ray outside the triangle is refused. The order is `u`, then `v`, then `u + v`.
4. The last number, `wn`, gives the hit's distance as `wn / det`. The hit test compares `wn` with `eps * det`, with no divide. The distance test takes the one reciprocal of `det`.

## Variants

| You want | Call | Costs a divide? |
|---|---|---|
| Is there a hit beyond `eps`? | `sh4der_raytri_num`, then `sh4der_raytri_hit` | No |
| How far is the hit? | `sh4der_raytri_num`, then `sh4der_raytri_t` | One reciprocal |
| Many rays, one direction | `sh4der_raytri_dir_prep` once, then `sh4der_raytri_dir_hit` per ray | One reciprocal a triangle, at prepare |

The prepared form (`sh4der_raytri_dir_t`) keeps the triangle's corner, edges, the scaled cross product and direction, and a flag: 64 bytes a triangle.

## Settings

There are no `SH4DER_` macros. The callers set `eps` and `reach`. The two constants below are fixed in the header.

| Setting | Value | What it does |
|---|---|---|
| `eps` (`sh4der_raytri_hit`, `sh4der_raytri_dir_hit`) | the caller's | How far along the ray a hit must be to count |
| `reach` (`sh4der_raytri_t`) | the caller's | The longest distance that counts. A hit at or beyond it gives -1 |
| Parallel band (`sh4der_raytri_num`) | `1e-9` | A ray with `-1e-9 < det < 1e-9` is refused |
| Distance floor (`sh4der_raytri_t`) | `1e-4` | A distance at or below it gives -1 |
| Parallel band (`sh4der_raytri_dir_prep`) | `1e-9` on the size of det | A triangle whose det is 1e-9 or less in size is edge-on and is not tested |

## Pitfalls

- **It is not watertight.** Each triangle is worked out from its own corner and edges. A ray through an edge two triangles share is taken by at least one of them in the cases the test samples, but no proof covers every ray. Do not use it as an edge test that must never leak.
- **The hit test has no far limit.** `sh4der_raytri_hit` says "is the hit beyond `eps`", at any distance. Only `sh4der_raytri_t` takes a `reach`. Say so in the caller if far hits matter.
- **A NaN direction or origin misses.** The numbers come out NaN, and every comparison with NaN is false. The numerators are still returned as numbers, so check the return of `sh4der_raytri_num` and do not use a NaN direction as a test of anything.
- **The two parallel bands differ at exactly 1e-9.** `sh4der_raytri_num` refuses `-1e-9 < det < 1e-9`, so `|det| == 1e-9` passes. `sh4der_raytri_dir_prep` accepts only `|det| > 1e-9`, so `|det| == 1e-9` is refused. Keep each call's rule; do not compare results across the two forms at that edge.
- **Read `n.det`, `n.un`, `n.vn`, `n.wn`, not the raw cross products.** For a negative `det` they are the values with the sign taken off, which is what `sh4der_raytri_hit` and `sh4der_raytri_t` expect.
- **`recips` must not be NULL** in `sh4der_raytri_t`. Pass a local counter when you do not need the count.
- **A host tool keeps its own arithmetic.** `tools/ao_bake_core.h` scales its numbers by the reciprocal before it compares them. That is a different arithmetic, and it stays as it is; do not swap it for this header without checking its results.
- **The reciprocal is SH4ZAM's.** On the SH-4 it is an approximation (FSRRA through SH4ZAM), so a result there is not guaranteed to match the host bit for bit. The host test checks the arithmetic on SH4ZAM's software back end.

## Checks

`test/raytri_test.c`, run by `make test` and `make test-shz`. It covers:

- a parallel ray is refused; a triangle and its reverse take the same ray from above and below;
- a ray through the edge at `u = 0` and one through the edge at `u + v = 1` hit, and one just past the second misses;
- the distance of the `u = 0` ray is exactly 1, and a reach under it gives -1; a distance under 1e-4 gives -1; a NaN ray misses;
- the shared diagonal of a quad is taken by a ray from each side;
- random rays, half aimed near the triangle: the hit and the distance agree, and the prepared form agrees with the general one within a small tolerance;
- rays aimed at the limits of each test, to exercise every branch.

The test samples; it is not a proof.

## Related

- [Mesh corner shading [aomesh]](aomesh.md): the baked occlusion over a triangle mesh, the first caller.
- [Baked occlusion [aobake]](aobake.md): the baked occlusion against exact shapes (spheres, boxes, a plane). It does its own tests.
- `demo/psm/bench/ray_kernels.h` and `demo/psm/bench/ray_test.c`: the ray bench, a second caller.
- [Shadows and occlusion](../start-here/genre-shadows.md): the genre guide that lists the bakes that use this.
- [Call orders](../start-here/call-orders.md) and [What do you want to make?](../start-here/what-do-you-want.md): where this routine sits among the others.

Header: [include/sh4der_raytri.h](../../include/sh4der_raytri.h). Test: [test/raytri_test.c](../../test/raytri_test.c).
