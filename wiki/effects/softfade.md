---
title: "Soft edges for light [softfade]: a glow or a beam fades out at a wall"
tags: [effect, softfade, light]
updated: 2026-12-06
sources: [include/sh4der_softfade.h, test/softfade_test.c, README.md "The softfade effect", README.md "Softfade tuning", demo/psm/ao/ao4_lamp.h]
---
# Soft edges for light [softfade]: a glow or a beam fades out at a wall

**What you will learn:** how to make a light (a glow, a pool or a beam) die softly at the walls and floors you name, instead of being cut off on a hard line; the three steps (near, fit, fade); the calls in order; and the mistakes to avoid.
**For:** a programmer whose lamp's halo is cut by a wall on a hard straight line, or whose headlight beam runs through a barrier.

> **In plain words.** A glow, a pool of light or a beam is normally cut off by a wall on a hard, straight line. This effect fades the light out as it nears a wall or floor that the program has been told about, so the edge goes soft. The program tells the function where the walls and floors are. The function then lowers the light at each corner (vertex) of the shape that is near one of them. It knows only the walls and floors you name. It does not know about cars or people. Use it for a lamp's glow in a room's corner, or a headlight beam that runs into a kerb. Words you may not know are in the [glossary](../glossary.md).

## Try this first

1. Make the fade distance once, at load: `sh4der_softfade_make(&f, SH4DER_SOFTFADE_DIST)`. `SH4DER_SOFTFADE_DIST` is 0.30 m. It is the distance in front of a surface over which the light comes back to full strength.
2. Give each call only the surfaces near the light. `SH4DER_SOFTFADE_MAX` is 8: a call takes at most 8 planes and 8 walls. Pass more than that and the call gives no fade.
3. For each light, check first with `sh4der_softfade_near`. A 0 means no surface is close enough to matter: draw the light plain.
4. For a four-vertex halo, scale its radius and its alpha by the number that `sh4der_softfade_fit` returns. For a ring halo (a round glow made of several rings of corner points, each with its own brightness, built by `sh4der_bloom_rings`, which takes up to `SH4DER_BLOOM_RINGS_MAX` 8 rings), fade its vertices with `sh4der_softfade_levels`. For a beam (built by `sh4der_pool_beam`, which uses `SH4DER_POOL_BEAM_ROWS` 3 arcs by default and at most `SH4DER_POOL_BEAM_ROWS_MAX` 4; an arc is a curved row of corner points across the beam, at one distance along its length), fade its vertices with `sh4der_softfade_argb`.
5. Point each plane's normal toward the lit side. If it points the wrong way, everything in front of the plane goes dark.

Header: [sh4der_softfade.h](../../include/sh4der_softfade.h). The test program is `test/softfade_test.c`, run by `make test`. A working example: the lamp's halo in `demo/psm/ao/ao4_lamp.h`. Guide: [Light and glow](../start-here/genre-light-and-glow.md).

## What it does

The fade works from the surfaces you name, not from the picture. The PVR (the Dreamcast's graphics chip) cannot read the depth behind a pixel, so the picture does not say where a wall is. The program does know where its walls are, so the main CPU (the SH-4) takes light away at the vertices near them.

There are two kinds of surface:

- A **plane** is an endless flat surface: a floor, or a wall that runs for ever. It is a unit normal pointing toward the lit side, and a point on the plane.
- A **wall** is a plane that exists only over a rectangle. It is given by a centre, one unit axis in the plane, and two half sizes. A barrier does not fade a light that sits far out along the line of its surface. Past the rectangle's edge, the wall's effect dies away over the fade distance.

There are three steps, to be called in this order:

- **Near** asks whether any surface is close enough to the light for a fade to matter. If not, draw the light plain.
- **Fit** gives one number, 0 to 1, for a four-vertex halo. Multiply the halo's radius and its alpha by it, so the quad never reaches the surface. The glow shrinks near a wall; it does not fade into it. No extra vertices are needed.
- **Fade** works out the share of light that each vertex keeps (its keep). The keep is 0 on or behind a surface, 1 from the fade distance in front of it, and a smooth step between the two. Where several surfaces act, their keeps multiply together. This needs vertices where the light acts, so use rings or beam arcs.

The header only works out the numbers. It draws nothing, and it needs no video memory and no PVR pass.

## When to use it

- A lamp's halo in a room's corner, or near a floor.
- A headlight beam or a pool of light that runs into a kerb, a barrier or a building front.
- A muzzle flash in a corridor.
- Not for a fade against a car, a person or any curved shape. Those are not planes or rectangles, and the fade reads no depth.

## How to add it

What you need: the positions of the walls and floors near your lights, the light's centre and radius, and your halo or beam's vertices in world space.

### At load

1. Call `sh4der_softfade_make(&f, SH4DER_SOFTFADE_DIST)` once. It works out one reciprocal (one divided by the distance) up front, so do not call it per vertex.
2. For each floor or endless wall, call `sh4der_softfade_plane(&pl[i], point, normal)`. The normal is a unit vector toward the lit side.
3. For each barrier or building front, call `sh4der_softfade_wall(&wl[j], centre, normal, u, hu, hv)`. `u` is a unit axis in the wall, and `hu` and `hv` are the half sizes in metres. It returns 0 and writes nothing when a half size is not above 0.

### Each frame, for each light

4. Call `sh4der_softfade_near(&f, pl, np, wl, nw, centre, radius)`. Here `np` and `nw` are the numbers of planes and walls. If it returns 0, draw the light plain and go on to the next one.
5. For a four-vertex halo, call `k = sh4der_softfade_fit(&f, pl, np, wl, nw, centre, radius)`, then multiply its radius and its alpha by `k`. If `k` is 0, do not draw it.
6. For a ring halo, build its vertices with `sh4der_bloom_rings`. That gives the positions in `xyz`, and a level (how much light it carries) for each vertex in `level`. Then call `sh4der_softfade_levels(&f, pl, np, wl, nw, &xyz[0][0], 3u, level, nv)`. The stride, the gap from one vertex to the next, is counted in floats (3 for a packed x, y, z). If the result is 0, no vertex has any light left: do not send the mesh.
7. For a beam, or any mesh whose light is carried in its alpha byte, call `sh4der_softfade_argb(&f, pl, np, wl, nw, &v[0].x, sizeof v[0], &v[0].argb, sizeof v[0], nv)`. Its strides are in bytes. If the result is 0, no vertex has any light left: do not send it.
8. Send the faded halo, beam or glow in the translucent list, as you normally do. The triangles come from `sh4der_bloom_rings_tris` or `sh4der_pool_beam_tris`.

### Code sketch

```c
#include "sh4der_softfade.h"
#include "sh4der_pool.h"

static sh4der_softfade_t f;
static sh4der_softfade_plane_t pl[2];      /* the floor, and a wall behind the lamp */
static sh4der_softfade_wall_t wl[1];       /* a barrier: a plane over a rectangle */

void softfade_load(void) {
    static const float floor_pt[3] = { 0.0f, 0.0f, 0.0f }, floor_n[3] = { 0.0f, 1.0f, 0.0f };
    static const float wall_c[3] = { 4.0f, 1.5f, 0.0f }, wall_n[3] = { -1.0f, 0.0f, 0.0f }, wall_u[3] = { 0.0f, 0.0f, 1.0f };

    sh4der_softfade_make(&f, SH4DER_SOFTFADE_DIST);
    sh4der_softfade_plane(&pl[0], floor_pt, floor_n);
    sh4der_softfade_plane(&pl[1], wall_c, wall_n);
    (void)sh4der_softfade_wall(&wl[0], wall_c, wall_n, wall_u, 2.0f, 1.5f);
}

/* A glow of radius `radius` at `c`. Returns 1 when it may be sent. */
int softfade_halo(const float c[3], float radius, float *scale_out) {
    float k;

    if (!sh4der_softfade_near(&f, pl, 2u, wl, 1u, c, radius))
        return 1;                              /* no surface near: draw it plain */
    k = sh4der_softfade_fit(&f, pl, 2u, wl, 1u, c, radius);
    *scale_out = k;                            /* multiply the halo's radius and alpha by k */
    return k > 0.0f;
}

/* A beam's vertices, faded in place. Returns 1 when it has light left to send. */
int softfade_beam(sh4der_pool_vtx_t *v, unsigned nv) {
    const unsigned lit = sh4der_softfade_argb(&f, pl, 2u, wl, 1u, &v[0].x, sizeof v[0], &v[0].argb, sizeof v[0], nv);

    return lit != 0u;
}
```

### Settings that matter

From README "Softfade tuning". The first two rows are this header's macros. The last three belong to the other headers, and are listed here for reference.

| Macro | Default | What it does |
|---|---|---|
| `SH4DER_SOFTFADE_DIST` | 0.30 m | The distance in front of a surface over which the light comes back to full. A starting value. |
| `SH4DER_SOFTFADE_MAX` | 8 | The most planes, and the most walls, that one call takes. More than this and the call gives no fade. |
| `SH4DER_BLOOM_RINGS_MAX` | 8 | (`sh4der_bloom.h`) The most rings a ring halo takes. |
| `SH4DER_POOL_BEAM_ROWS` | 3 | (`sh4der_pool.h`) Arcs along a beam, the default. |
| `SH4DER_POOL_BEAM_ROWS_MAX` | 4 | (`sh4der_pool.h`) The most arcs along a beam. |

## Pitfalls

- **Planes and rectangles only.** Nothing fades against a car, a person or a curved shape. No depth is read.
- **The fade is per vertex.** Where a wall crosses the middle of a large triangle, the light can still show a hard edge somewhere inside that triangle. Give the light vertices where it acts: rings for a halo, and several arcs for a beam.
- **A light within the fade distance in front of a wall is dimmed too.** That is the look, not a bug. Shorten `SH4DER_SOFTFADE_DIST` if it dims too much.
- **Plane normals point toward the lit side.** If the normal points the wrong way, everything in front of the plane goes dark.
- **Walls need a unit axis in the wall.** `u` must be a unit vector lying in the plane, perpendicular to the normal. The other axis is made from the normal and `u`.
- **Batch past 8.** A call with more than `SH4DER_SOFTFADE_MAX` planes or walls gives no fade at all. For the two mesh forms (`sh4der_softfade_levels` and `sh4der_softfade_argb`, which fade every vertex of a mesh in one call), split the surfaces into batches of 8, and call the mesh form once per batch on the same vertices. The keeps multiply together, so the result matches a single call, to within a rounding step. The lamp demo does this.
- **The two mesh forms take strides in different units.** `sh4der_softfade_levels` takes its stride in floats (3 for a packed x, y, z). `sh4der_softfade_argb` takes its strides in bytes (`sizeof` the vertex). Mixing them up reads the wrong numbers.
- **Bad arguments mean no fade, silently.** `sh4der_softfade_near` returns 0, which draws the light plain. `sh4der_softfade_point` and `sh4der_softfade_fit` return 1. The mesh forms return the vertex count and change nothing. Check your values if a light never fades.
- **Call `sh4der_softfade_make` once.** It works out a reciprocal. Do not call it per vertex.
- **Keep the lists short.** Pass only the surfaces near the light. Each one adds a dot product and a smooth step for every vertex.

## Related

- [Light pools [pool]](pool.md): the beams and discs the mesh forms fade.
- [Sparks and tracers [spark]](spark.md): the camera-facing quads a halo can use.
- [Distance ramp [ramp]](ramp.md): the linear ramp used for fades by distance.
- [Light and glow](../start-here/genre-light-and-glow.md), [What do you want to make?](../start-here/what-do-you-want.md).
