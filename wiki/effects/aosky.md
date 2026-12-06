---
title: "Sky shading [aosky]: occlusion of the sky drawn into a shadow target"
tags: [effect, ao, psm, pvr, shadow]
updated: 2026-12-06
sources: [include/sh4der_aosky.h, test/aosky_test.c, README.md "The aosky effect", README.md "Aosky tuning"]
---
# Sky shading [aosky]: occlusion of the sky drawn into a shadow target

**What you will learn:** how to darken flat ground under props by drawing a few faint extra shadows into the sun's shadow target, with the real calls and settings.
**For:** a programmer who already draws the sun's shadow into a render target for a flat ground, and wants contact darkening under props without a bake.

> **In plain words.** The sun's shadow is drawn a few extra times, each time slid toward a different patch of sky and drawn as faint black. Where those faint shadows pile up, the ground gets darker, the way it does under a prop. It adds no new picture and no new pass, because it rides on the sun's shadow target. It works on a flat ground that already has a sun shadow; it does not darken walls or moving things.

## What it looks like

A soft dark patch on the ground under and around props, strongest right under them and fading outward. With `SH4DER_AOSKY_FLOOR` at its default 0.5, ground that every sky direction is blocked from keeps half its light.

## How it works

The sun's casters are drawn once into the shadow target as the sun sees them. `sh4der_aosky_dir` draws the same casters again, once per sky direction, slid along that direction onto the ground and mapped into the target, each time as a faint black triangle. The directions sit on a ring at 60 degrees of elevation. The first is at 22.5 degrees. With 8 directions the rest are every 45 degrees; with fewer, the same ring is shared out evenly (k = 4 gives 90 degrees apart), so no direction runs along an axis-aligned wall. Each direction multiplies what is in the target by `1 - sh4der_aosky_alpha(k)`, so all k blocked leave `SH4DER_AOSKY_FLOOR` of the light.

The header is the maths and the walk. You own the casters, the target, the emit callback, the layer header and both scratch arrays. Header only, all `static inline`. The pieces that touch KallistiOS (`sh4der_aosky_header`) are under `_arch_dreamcast`.

## How to add it

1. At load, compile the directions' header: `sh4der_aosky_header(&hdr, 0)` (Dreamcast). The 0 is plain blending: every direction's triangles blend over what is there. Use 0; the depth-union form (1) does not work on the PVR.
2. Pick k, the number of sky directions: `k = sh4der_aosky_count(wanted)`. It rounds to 0, 1, 2, 4 or 8. 4 is a good start.
3. Describe your casters once: a `sh4der_aosky_casters_t` with `v`/`vn` (world-space vertices), `t`/`tn` (triangle indices, `uint16_t[3]` each) and `open` (NULL, or a byte per triangle that is 1 when its caster is not closed).
4. Own two scratch arrays at least as long as `vn`: `float xy[vn][2]` and `uint8_t ok[vn]`.
5. Write the emit callback, `void emit(void *user, const float a[2], const float b[2], const float c[2], float z, uint32_t argb, int blend)`. It receives one triangle in target pixels. Send it into your target's translucent list under `hdr`. No extra area check is needed: `sh4der_aosky_dir` already leaves out triangles with no area.
6. Each frame, in the target's map pass, after the sun's own casters have been sent, for each `d` below k:
   - `sh4der_aosky_slope(k, d, s)` fills the slide's slope `s[2]`.
   - `sh4der_aosky_dir(&casters, map, s, ground_y, size, z, sh4der_aosky_argb(k, strength), cull, 1, xy, ok, emit, user)`.
   - `map` is the sun map's row-form 4 x 4 matrix (`float[16]`), `ground_y` the ground's height, `size` the target's side in pixels (a square), `z` a depth for the triangles (any value for plain blending), `strength` 0 to 1 scales every direction's black, `cull` is 1 or -1 to send one side only, 0 for both, and the last 1 is the blend flag handed to your callback.
   - It returns how many triangles it emitted.
7. After the calls, load your own matrix into XMTRX again: `sh4der_aosky_dir` leaves its matrix there on the Dreamcast.

### One side

A closed mesh covers each texel of its shadow an even number of times, once by a face turned toward the direction and once by a face turned away. Sending only one sign of area (`cull` 1 or -1) draws the same shadow with half the vertices. It needs every caster closed and wound one way. A triangle whose caster is not closed (`open` set) is drawn on both sides regardless.

## Settings

| Macro | Value | What it does |
|---|---|---|
| `SH4DER_AOSKY_DIRS_MAX` | 8 | Most directions one call takes (the ring has eight) |
| `SH4DER_AOSKY_FLOOR` | 0.5 | Share of the ground's light left with every direction blocked |
| `SH4DER_AOSKY_Z0` | 1.25 | Direction 0's depth in the map pass; the sun's casters are at 1.0, the border at 2.0 |
| `SH4DER_AOSKY_ZSTEP` | 0.0625 | Each direction's step nearer |
| `SH4DER_AOSKY_XY_LIMIT` | 2048 | A triangle with a corner farther than this from the target is left out |
| `SH4DER_AOSKY_AREA_MIN` | 1.0e-3 | Target pixels squared: a smaller triangle is not sent |

`SH4DER_AOSKY_COT_EL` is cot(60 degrees), a constant rather than a choice. The darkening is built in K steps, one per direction, so more directions give a smoother result and cost more triangles sent. Use `sh4der_aosky_alpha(k)` for each direction's alpha when you build your own colour, and `sh4der_aosky_level` for the level after n directions are blocked.

## Which occlusion tool

| Tool | What it is | Where it runs |
|---|---|---|
| aosky (this page) | sky directions drawn as shadows into the sun's target | the ground only |
| [Baked corner shading [aobake]](aobake.md) (`sh4der_aobake.h`) | rays at exact spheres, boxes and a plane, one byte a vertex, once at load | any static geometry |
| [Corner darkening [ao]](ao.md) (`sh4der_ao.h`) | crease darkening from face angles, and a screen cavity cue | no rays, no target |
| [Sun shadow map [psm]](psm.md) (`sh4der_psm_pvr.h`) | the sun's shadow target this draws into | the target itself |

## Pitfalls

- A caster that is not closed, or wound both ways, draws the wrong darkening on one side. Check the casters' winding first.
- `sh4der_aosky_dir` leaves its matrix in XMTRX. Anything transformed after it with the old matrix is wrong.
- The map must be uniform. A vertex with `w <= 0` in a warped map drops its triangle, and nothing is clipped, so a warped map is not handled.
- The receiver is the flat ground. Walls, movers and self-shadowing are not drawn by this.
- Draw the directions after the sun's casters, in the same target, in the translucent list: they are faint black over the sun's grey.
- Do not use the depth-union header form (`sh4der_aosky_header(&hdr, 1)`).

## Related

- [Baked corner shading](aobake.md) (the per-vertex bake at load), [Corner darkening](ao.md) (crease and cavity), [Sun shadow map](psm.md) (the sun's shadow target this draws into)
- [limits: recommended](../limits/recommended-limits.md), [frame budget](../limits/frame-budget.md)
