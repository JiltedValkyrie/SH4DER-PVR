---
title: "Ray against a triangle [raytri]: one kernel for bakes and picks"
tags: [effect, routine, ray, triangle, bake, ao]
updated: 2026-12-06
sources: [include/sh4der_raytri.h, test/raytri_test.c, include/sh4der_aomesh.h, demo/psm/bench/ray_kernels.h, README.md "The raytri effect", AGENTS.md]
---
# Ray against a triangle [raytri]: one kernel for bakes and picks

**What you will learn:** what it means to ask whether a ray hits a triangle, how the header works out the answer, which of its three calls to use, and what it cannot promise.
**For:** a programmer who casts rays at triangles (for a bake, a shadow test or a mouse pick) and wants the same answer everywhere, with no divide where none is needed.

> **In plain words.** Picture a torch beam aimed in one direction at a sheet of card floating in the air. Does the beam hit the card, and if it does, how far along the beam does it land? This header is the sum that answers that, for one beam and one sheet. It works out a few numbers, checks each one against a simple rule, and only then does the one division needed for a distance. The mesh bake (the baked corner shading over a triangle mesh) calls this one copy. The ray timing test uses the first step from this header, then applies its own test for the parallel case, so the two can differ at one exact edge (see the pitfalls). The host bake tool (the one that runs on a computer, not on the Dreamcast) keeps its own arithmetic.

## What it looks like

Nothing shows on screen. It is a routine: a bake or a test calls it, and the caller decides what to do with a hit. The header has no tuning macros, so there is nothing to set.

## How to add it

The header is `include/sh4der_raytri.h`. It includes `sh4der_core.h`, so SH4ZAM (the maths library) must be linked, as for every other header here.

1. **Test one ray against one triangle, and keep its numbers.** Give the ray's start point `o` and its direction `d`. Give the triangle's corner `a`, and the two edges that leave that corner: `e1` (= b - a) and `e2` (= c - a). Keep the result in a `sh4der_raytri_num_t`:

       sh4der_raytri_num_t n;
       if (sh4der_raytri_num(o, d, a, e1, e2, &n)) {
           /* n is valid: a hit still needs one of the two calls below */
       }

   The call returns 0 when the ray runs (nearly) parallel to the triangle's plane, or when its hit point lies outside the triangle. It returns 1 and fills in `n` otherwise.
2. **Ask whether it hits, with no divide.** `sh4der_raytri_hit(&n, eps)` returns 1 when the ray meets the triangle further along the ray than `eps`. It counts a hit from either face, at any distance.
3. **Ask how far it hits, with one divide.** Start with `uint32_t recips = 0;`, then call `float t = sh4der_raytri_t(&n, reach, &recips);`. It returns the distance `t` when that distance is above 1e-4 and below `reach`, and -1 otherwise. The call takes one reciprocal (one divided by a number), and each time it does, it adds one to `recips`. So `recips` counts the reciprocals taken. The mesh bake reads that count: it passes its own counter and returns the total in the `recips` field of its stats (`sh4der_aomesh_stats_t`). The pointer must not be NULL. A caller that does not need the count passes a local counter.
4. **Many rays in one direction, over many triangles.** Prepare each triangle once for the direction with `sh4der_raytri_dir_prep(&p, a, e1, e2, d);`. Then test each ray with `sh4der_raytri_dir_hit(&p, o, eps);`. The distance `eps` is measured in units of the ray's `d`. A triangle that is edge-on to `d` (the ray runs along its plane) has `p.ok == 0`, and never hits.

Every call takes the caller's own vectors (`float[3]`). Nothing is allocated.

## What it does

The arithmetic starts from the triangle's corner and its two edges. Each step can refuse the ray early.

1. The determinant `det = e1 . (d x e2)` is the first test. It is one number made from the ray and the triangle, and it is zero when the ray runs parallel to the triangle's plane. When `det` is within 1e-9 of zero, the ray is parallel to the plane, and it is refused.
2. When `det` is negative, the sign is taken off once: `det`, `un`, `vn` and `wn` are each negated. A negate is exact, so this is the same test that a version checking both faces would give.
3. Two more numbers, `un` and `vn`, say where the ray crosses the plane, measured along the triangle's two edges. Each is compared with `det`. A ray that crosses outside the triangle is refused. The order is `u`, then `v`, then `u + v`.
4. The last number, `wn`, gives the hit's distance as `wn / det`. The hit test compares `wn` with `eps * det`, so it needs no divide. The distance test takes the one reciprocal of `det`.

## Variants

| You want | Call | Costs a divide? |
|---|---|---|
| Is there a hit beyond `eps`? | `sh4der_raytri_num`, then `sh4der_raytri_hit` | No |
| How far is the hit? | `sh4der_raytri_num`, then `sh4der_raytri_t` | One reciprocal |
| Many rays, one direction | `sh4der_raytri_dir_prep` once, then `sh4der_raytri_dir_hit` for each ray | One reciprocal a triangle, at prepare |

The prepared form (`sh4der_raytri_dir_t`) keeps the triangle's corner `a`, its edges `e1`, and `e2` divided by `det` (`e2q`). It also keeps the cross product of the direction and `e2`, divided by `det` (`h`), and the direction divided by `det` (`dq`). Last is `ok`, a flag: 1 for a triangle that is not edge-on to the direction, and 0 for one that is. That is 64 bytes per triangle.

## Settings

There are no `SH4DER_` macros. The caller sets `eps` and `reach`. The rest are fixed in the header.

| Setting | Value | What it does |
|---|---|---|
| `eps` (`sh4der_raytri_hit`, `sh4der_raytri_dir_hit`) | the caller's | How far along the ray a hit must be to count |
| `reach` (`sh4der_raytri_t`) | the caller's | The longest distance that counts. A hit at or beyond it gives -1 |
| Parallel limit (`sh4der_raytri_num`) | `1e-9` | A ray with `-1e-9 < det < 1e-9` is refused, because it runs too close to parallel |
| Distance floor (`sh4der_raytri_t`) | `1e-4` | A distance at or below it gives -1 |
| Parallel limit (`sh4der_raytri_dir_prep`) | `1e-9` on the size of det | A triangle whose det is 1e-9 or less in size is edge-on, and is not tested |

## Pitfalls

- **It is not watertight.** Watertight means that a ray crossing the seam between two triangles never slips through the gap. Each triangle here is worked out from its own corner and edges. A ray through an edge that two triangles share is taken by at least one of them in the cases the test samples. But no proof covers every ray. Do not use it as an edge test that must never leak.
- **The hit test has no far limit.** `sh4der_raytri_hit` asks whether the hit is beyond `eps`, at any distance. Only `sh4der_raytri_t` takes a `reach`. If far hits matter to you, check the distance in your own code.
- **A NaN direction or origin always misses.** NaN ("not a number") is what a bad floating-point sum gives. Every comparison with NaN is false. `sh4der_raytri_num` still returns 1 for a NaN direction or origin, and it fills in NaN numbers, so its return value does not catch the NaN. The hit and the distance from those numbers are misses (0 and -1). Never use a NaN direction for any result.
- **The two parallel limits differ at exactly 1e-9.** `sh4der_raytri_num` refuses `-1e-9 < det < 1e-9`, so `|det| == 1e-9` passes. `sh4der_raytri_dir_prep` accepts only `|det| > 1e-9`, so `|det| == 1e-9` is refused. Keep each call's own rule. Do not compare the results of the two forms at that exact edge.
- **Read `n.det`, `n.un`, `n.vn` and `n.wn`, not your own copies of the intermediate numbers.** For a negative `det`, these hold the values with the sign taken off, which is what `sh4der_raytri_hit` and `sh4der_raytri_t` expect.
- **`recips` must not be NULL** in `sh4der_raytri_t`. Pass a local counter if you do not need the count.
- **The host bake tool keeps its own arithmetic.** `tools/ao_bake_core.h` scales its numbers by a reciprocal (one divided by `det`) before it compares them. That is a different arithmetic, and it stays as it is. Do not swap it for this header without checking its results.
- **The reciprocal is SH4ZAM's.** On the SH-4 chip it is an approximation, made with SH4ZAM's fast instruction FSRRA. So a result on the console is not guaranteed to match the host bit for bit. The host test checks the arithmetic on SH4ZAM's software back end (the version of the maths that runs on a computer).

## Checks

`test/raytri_test.c` runs with `make test` and `make test-shz`. It covers:

- a parallel ray is refused, and a triangle and its reverse take the same ray from above and from below;
- a ray through the edge at `u = 0`, and one through the edge at `u + v = 1`, both hit, and one just past the second misses;
- the distance of the `u = 0` ray is exactly 1, and a reach under it gives -1; a distance under 1e-4 gives -1; a NaN ray misses;
- the shared diagonal of a quad is taken by a ray from each side;
- random rays, half of them aimed near the triangle: the hit and the distance agree, and the prepared form agrees with the general one within a small tolerance;
- rays aimed right at each test's limit, so that every branch runs.

The test samples the cases above. It is not a proof.

## Related

- [Mesh corner shading [aomesh]](aomesh.md): the baked occlusion over a triangle mesh, one of the two places that call this routine (the other is the ray timing test below).
- [Baked occlusion [aobake]](aobake.md): the baked occlusion against exact shapes (spheres, boxes, a plane). It does its own tests.
- `demo/psm/bench/ray_kernels.h` and `demo/psm/bench/ray_test.c`: a timing test, a second caller.
- [Shadows and occlusion](../start-here/genre-shadows.md): the genre guide that lists the bakes that use this.
- [Call orders](../start-here/call-orders.md) and [What do you want to make?](../start-here/what-do-you-want.md): where this routine sits among the others.

Header: [include/sh4der_raytri.h](../../include/sh4der_raytri.h). Test: [test/raytri_test.c](../../test/raytri_test.c).
