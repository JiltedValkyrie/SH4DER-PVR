---
title: "Baked corner shading [aobake]: baked occlusion against exact shapes"
tags: [effect, ao, bake, load, host]
updated: 2026-12-06
sources: [include/sh4der_aobake.h, test/aobake_test.c, tools/ao_bake_core.h, test/ao_bake_test.c, demo/pl4nar/tools/map_ao.c, README.md "The aobake effect"]
---
# Baked corner shading [aobake]: baked occlusion against exact shapes

**What you will learn:** how to bake one shading byte a vertex so corners and the ground under props come out darker, on the console at load or on your PC at build time.
**For:** a programmer with still scenery who wants contact shadows in the vertex colour, paid once.

## What it is

Before the scene runs, the bake walks every vertex and casts a fan of rays into the space above it. A ray that hits something nearby takes away some light: the closer the hit, the more it takes. The vertex gets one byte, 255 for fully open and 0 for fully closed. Each frame you just multiply the ambient (shadowless) light by that byte.

**What it looks like:** room corners darken softly, the floor under a box gets a dark halo, and things look like they rest on the ground.

## The two variants

| Variant | What it does | Where it runs |
|---|---|---|
| **Console bake** (`include/sh4der_aobake.h`, start here) | Rays against exact shapes you list: spheres, boxes and an optional flat floor. | On the Dreamcast at load. |
| **Host bake tool** (`tools/ao_bake_core.h`) | The same rule against any triangle list, plus a fix for points sunk inside solids and a wrap for a street that repeats. | On your PC at build time only. The console keeps the bytes. |

Both use the same ray set, so a shape baked both ways gets close to the same bytes.

## Try this first

1. Describe your scenery as boxes and spheres in a `sh4der_aobake_occl_t`, with `ground = 1` and `ground_y` at the floor.
2. `sh4der_aobake_rays(dirs, SH4DER_AOBAKE_RAYS)` into a `float dirs[64][3]` you own.
3. `sh4der_aobake_bytes(&occl, p, n, count, dirs, SH4DER_AOBAKE_RAYS, SH4DER_AOBAKE_REACH, SH4DER_AOBAKE_PUSH, out, NULL)`.
4. Each frame: ambient x `sh4der_aobake_open(out[i], 0)`.

Header: [include/sh4der_aobake.h](../../include/sh4der_aobake.h).

## How to add it

### Console bake

1. At load, fill the occluders:
   - `sh4der_aobake_sph_t { float c[3], r; }` a sphere, `sh4der_aobake_box_t { float lo[3], hi[3]; }` a box.
   - `sh4der_aobake_occl_t occl = { sph, nsph, box, nbox, ground, ground_y };`
2. `sh4der_aobake_rays(dirs, nrays)`: the fixed ray set into a `float dirs[nrays][3]` you own (12 bytes a ray).
3. `sh4der_aobake_bytes(&occl, p, n, count, dirs, nrays, reach, push, out, tick)`:
   - `p`, `n`: `float[count][3]` positions and unit normals.
   - `out`: `count` bytes you own.
   - `tick`: a function called every 64 vertices to keep a watchdog quiet, or NULL.
4. Keep the bytes. Each frame, `sh4der_aobake_open(byte, exaggerate)` gives the 0..1 share to multiply into the ambient light. With `exaggerate` 1 the darkening is doubled (`2a - 1`, not under 0).
5. For one point: `sh4der_aobake_at(&occl, p, n, dirs, nrays, reach, push)` gives the open share 0..1.

### The host bake tool (`tools/ao_bake_core.h`)

Plain C with libc; include it only in a tool that runs on your PC.

1. `aob_init(&b, ot, closed, n)`: `ot` is `float[n][3][3]` triangles, `closed` one byte a triangle (1 for a triangle of a closed object wound one way, may be NULL). Returns 0 when out of memory. The arrays stay yours and must outlive `b`.
2. Per vertex: `a = aob_at(&b, p, n, &inside)` gives the open share 0..1; `aob_byte(a)` the byte.
3. If `inside` is set the point is sunk in a solid and would bake black. Either:
   - `aob_at_in(&b, vi, v, n, tri, m, &a)`: bake it a little way toward the middles of its own `m` triangles (returns 1 if it found an outside point), or
   - flag it and run `aob_fill(bytes, flags, w, h, stride)` on a grid: each flagged byte takes the mean of its unflagged neighbours.
4. A street that repeats every `period` metres along z: first `aob_wrap(ot, closed, n, period, out, out_closed, cap)`, which copies the triangles near each end to the far side, then `aob_init` on `out`.
5. `aob_free(&b)` at the end. Write the bytes into a generated source file the console build includes.

`demo/pl4nar/tools/map_ao.c` is a working client.

## Settings

Console bake (README "Aobake tuning"; start values, each call takes its own):

| Macro | Value | What it does |
|---|---|---|
| `SH4DER_AOBAKE_RAYS` | 64 | Rays a vertex. Fewer is faster and blotchier |
| `SH4DER_AOBAKE_REACH` | 3.0 | Metres a ray looks for an occluder |
| `SH4DER_AOBAKE_PUSH` | 0.02 | Metres a ray starts off its surface |

Host tool (`tools/ao_bake_core.h`):

| Macro | Value | What it does |
|---|---|---|
| `AOB_RAYS` | 64 | Rays a point |
| `AOB_R` | 2.5 | Metres of reach (a room or a street; a coarse road grid can use 10 m, scaled by `AOB_R / 10`) |
| `AOB_PUSH` | 0.02 | Metres off the surface a ray starts |
| `AOB_INSIDE` | 0.25 | Share of rays hitting the back of a closed triangle that marks a point as inside |

## Pitfalls

- **Bake once, never a frame.** A moving object needs a new bake; leave movers out of the occluders.
- **It is a multiply on ambient light.** It does not dim direct sun. If it hardly shows in a sunny scene, see [aolook](aolook.md).
- **A point inside a sphere or a box is black (0).** Right for a point sunk into a prop, wrong if your shapes are a little too big: check their extents.
- **Grazing contact does not count.** A ray that only touches a box face misses it.
- **0 rays or a reach of 0 give 255 everywhere.** Nothing breaks, but nothing darkens.
- **Host tool: a sunk vertex bakes black** unless you fill it or bake it inside.
- **Host tool: the wrap copies only what is within `AOB_R` of an end.** Change `AOB_R` and rebake the whole scene.
- **Never ship the host tool in a console build.** It uses libc and malloc.

## See also

- [aomesh](aomesh.md): the console bake over a triangle mesh, with a ground grid.
- [ao](ao.md): crease darkening and a screen cavity cue, no rays.
- [aolook](aolook.md): make the baked darkening read more strongly.
- [Static lights](../methods/static-lights.md): why sky occlusion is baked once whatever the sun does.
