---
title: "Baked corner shading [aobake]: baked occlusion against exact shapes"
tags: [effect, ao, bake, load, host]
updated: 2026-12-06
sources: [include/sh4der_aobake.h, test/aobake_test.c, tools/ao_bake_core.h, test/ao_bake_test.c, demo/pl4nar/tools/map_ao.c, README.md "The aobake effect"]
---
# Baked corner shading [aobake]: baked occlusion against exact shapes

**What you will learn:** how to work out one shading byte for each vertex, so corners and the ground under props come out darker. You can do it on the console while the level loads, or on your PC when you build the game.
**For:** a programmer with scenery that does not move, who wants soft contact shadows in the vertex colours and wants to pay for them only once.

## What it is

Corners, and the ground right under an object, are darker in real life because less light reaches them. This is called ambient occlusion. This effect works it out once, before the scene runs, which is called baking.

The bake visits every vertex and sends a fan of rays out into the space above the surface. When a ray hits something nearby, the vertex loses some light, and the closer the hit, the more it loses. Each vertex ends up with one byte: 255 means fully open, 0 means fully closed in. While the game runs, you multiply the ambient light (the soft, shadowless light that comes from all around) by that byte.

**What it looks like:** room corners darken softly, the floor round a box gets a dark rim, and objects look like they rest on the ground.

## The two ways to bake

| Way | What it does | Where it runs |
|---|---|---|
| **Console bake** (`include/sh4der_aobake.h`, start here) | Casts rays against simple shapes you list: spheres, boxes and, if you want, a flat floor. | On the Dreamcast, while the level loads. |
| **PC bake tool** (`tools/ao_bake_core.h`) | The same rule against any list of triangles. It also fixes points that sit sunk inside a solid, and it handles a street that repeats along its length. | On your PC when you build the game. The console only keeps the finished bytes. |

Both use the same set of ray directions, so a shape baked both ways comes out with nearly the same bytes.

## Try this first

1. Describe your scenery as boxes and spheres in a `sh4der_aobake_occl_t` (the list of things that block light), with `ground = 1` and `ground_y` set to the floor's height.
2. Call `sh4der_aobake_rays(dirs, SH4DER_AOBAKE_RAYS)` to fill a `float dirs[64][3]` array that you own with the ray directions.
3. Call `sh4der_aobake_bytes(&occl, p, n, count, dirs, SH4DER_AOBAKE_RAYS, SH4DER_AOBAKE_REACH, SH4DER_AOBAKE_PUSH, out, NULL)`.
4. Every frame, multiply each vertex's ambient light by `sh4der_aobake_open(out[i], 0)`.

Header: [include/sh4der_aobake.h](../../include/sh4der_aobake.h).

## How to add it

### Console bake

1. At load, fill in the shapes that block light:
   - a sphere is a `sh4der_aobake_sph_t { float c[3], r; }` (centre and radius);
   - a box is a `sh4der_aobake_box_t { float lo[3], hi[3]; }` (its lowest and highest corners);
   - put them together with `sh4der_aobake_occl_t occl = { sph, nsph, box, nbox, ground, ground_y };`.
2. Call `sh4der_aobake_rays(dirs, nrays)`. It writes the fixed set of ray directions into a `float dirs[nrays][3]` array that you own (12 bytes for each ray).
3. Call `sh4der_aobake_bytes(&occl, p, n, count, dirs, nrays, reach, push, out, tick)`. Its arguments:
   - `p` and `n`: `float[count][3]` arrays of the vertex positions and their unit normals (the direction each surface faces).
   - `out`: an array of `count` bytes that you own; the bake writes the results here.
   - `tick`: a function the bake calls every 64 vertices, so you can keep a watchdog timer from firing during a long bake. Pass NULL if you do not need one.
4. Keep the bytes. Every frame, `sh4der_aobake_open(byte, exaggerate)` turns a byte into a share from 0 to 1, which you multiply into the ambient light. With `exaggerate` set to 1 the darkening is doubled: the share becomes `2a - 1`, never below 0.
5. To bake a single point, call `sh4der_aobake_at(&occl, p, n, dirs, nrays, reach, push)`. It returns the open share from 0 to 1.

### The PC bake tool (`tools/ao_bake_core.h`)

This is plain C using the standard C library. Include it only in a tool that runs on your PC.

1. Call `aob_init(&b, ot, closed, n)`. Here `ot` is a `float[n][3][3]` array of triangles, and `closed` has one byte for each triangle: 1 for a triangle that belongs to a closed object whose triangles all face the same way (outward), or the whole array may be NULL. It returns 0 when it runs out of memory. The arrays stay yours, and they must stay alive as long as `b` is used.
2. For each vertex, `a = aob_at(&b, p, n, &inside)` gives the open share from 0 to 1, and `aob_byte(a)` turns it into a byte.
3. If `inside` comes back set, the point is sunk inside a solid object and would bake black. You have two ways to fix it:
   - call `aob_at_in(&b, vi, v, n, tri, m, &a)`, which bakes it again from points moved a little way (0.3 of the distance) toward the middles of the triangles that use this vertex. `tri` is your list of triangles as index triples into `v`, and `m` is how many triangles that list holds; only the triangles that use vertex `vi` count. It returns 1 if it found such a point outside the solid, or
   - mark the point, and afterwards run `aob_fill(bytes, flags, w, h, stride)` on a grid of bytes: each marked byte takes the average of its unmarked neighbours.
4. For a street that repeats every `period` metres along z, first call `aob_wrap(ot, closed, n, period, out, out_closed, cap)`. Here `ot` is your `n` triangles, `closed` says for each one whether it belongs to a closed object (it may be NULL), `out` and `out_closed` are the arrays it writes the triangles and their flags into, and `cap` is the most triangles it may write. It returns how many it wrote. It copies the triangles near each end of the street to the far end, so the ends shade each other as they would in the repeated street. Then call `aob_init` on `out`.
5. Call `aob_free(&b)` at the end. Write the bytes into a generated source file that the console build includes.

`demo/pl4nar/tools/map_ao.c` is a working example of a program that uses the tool.

## Settings

Console bake. These are the README's "Aobake tuning" starting values; you pass each one to the calls yourself.

| Macro | Value | What it does |
|---|---|---|
| `SH4DER_AOBAKE_RAYS` | 64 | Rays for each vertex. Fewer is faster but blotchier |
| `SH4DER_AOBAKE_REACH` | 3.0 | How far, in metres, a ray looks for something that blocks it |
| `SH4DER_AOBAKE_PUSH` | 0.02 | How far off its surface, in metres, a ray starts, so it does not hit its own surface |

PC bake tool (`tools/ao_bake_core.h`):

| Macro | Value | What it does |
|---|---|---|
| `AOB_RAYS` | 64 | Rays for each point |
| `AOB_R` | 2.5 | How far, in metres, a ray looks (right for a room or a street; for a coarse road grid that wants 10 m, scale the scene by `AOB_R / 10` before the bake, so the 2.5 m reach covers 10 m of the real road) |
| `AOB_PUSH` | 0.02 | How far off its surface, in metres, a ray starts |
| `AOB_INSIDE` | 0.25 | If more than this share of a point's rays hit the back of a closed object's triangles, the point counts as inside the object |

## Pitfalls

- **Bake once, never every frame.** An object that moves would need a new bake, so leave moving objects out of the shapes.
- **It only dims the ambient light.** It does not dim direct sunlight. If the darkening hardly shows in a sunny scene, see [Corner darkening look [aolook]](aolook.md).
- **A point inside a sphere or a box bakes black (0).** That is right for a point sunk into a prop, but wrong if your shapes are a little too big, so check their sizes.
- **A ray that only grazes a box does not count.** A ray that just touches a box's face is treated as a miss.
- **0 rays, or a reach of 0, give 255 everywhere.** Nothing breaks, but nothing darkens either.
- **PC tool: a sunk vertex bakes black** unless you fill it with `aob_fill` or bake it with `aob_at_in`.
- **PC tool: the street wrap copies only triangles within `AOB_R` of an end.** If you change `AOB_R`, rebake the whole scene.
- **Never put the PC tool in a console build.** It uses the standard C library and `malloc`.

## See also

- [Baked occlusion over a triangle mesh [aomesh]](aomesh.md): the console bake against a triangle mesh, with a grid of bytes for the ground.
- [Corner darkening [ao]](ao.md): crease darkening and a screen cavity hint, with no rays.
- [Corner darkening look [aolook]](aolook.md): make the baked darkening easier to see.
- [Static lights](../methods/static-lights.md): why the occlusion of the sky is baked once, whatever the sun does.
