---
title: "Screen spotlight [torch]: how to add a flashlight with no light source"
tags: [effect, torch, post]
updated: 2026-12-06
sources: [include/sh4der_torch.h, src/sh4der_torch.c, include/sh4der_guard.h, README.md "The torch effect", README.md "Torch tuning", demo/main.c, demo/torchwalk_ab.c, test/torch_test.c]
---
# Screen spotlight [torch]: how to add a flashlight with no light source

**What you will learn:** how the four parts of the flashlight fit together, how the darkness gate and the power ramp switch it, the calls that build its two screen layers, and the anti-aliasing trap.
**For:** a programmer adding a first-person flashlight, a miner's lamp or a vehicle's head lamps to a dark level.

> **In plain words.** A flashlight with no real light in the scene. A round patch of the screen stays bright, with a hot middle. The dark outside the circle is pushed darker, and the lit area fades with distance, so far walls fade to black. The effect switches on in dark places and off in daylight. It holds between two thresholds, so it does not flicker at the edge. It is two screen layers, plus a little light added to the nearby vertices. It uses no texture and no video memory.

## Try this first

Start from these values, which are the header's defaults.

1. At load: `sh4der_torch_headers(hdr)` for the two layers, `sh4der_torch_gate_reset(&gate)`, and `tan_r = sh4der_torch_tan_of_cos2(0.8597f)`. That puts the edge about 22 degrees off the view axis.
2. Switch: on below `SH4DER_TORCH_ON_LO` 0.12 baked luminance, off above `SH4DER_TORCH_OFF_HI` 0.22.
3. Optional: multiply `k` by `sh4der_torch_dark(lum)`, full up to `SH4DER_TORCH_DARK_LO` 0.30 and none from `SH4DER_TORCH_DARK_HI` 0.80.
4. Near light: `SH4DER_TORCH_NEAR_WU` 7.0 world units.
5. Reach: the fog fades from `SH4DER_TORCH_FOG_NEAR` 2.0 to `SH4DER_TORCH_FOG_FAR` 6.0 world units.
6. Power: `SH4DER_TORCH_RISE_S` 0.2 seconds to full, `SH4DER_TORCH_FALL_S` 0.8 seconds to none.
7. Carve edge: `SH4DER_TORCH_UMAX` 1.6, or `sh4der_torch_umax` for your screen so the corners are covered.

The distances are in world units of about 3 metres each, the scale the header's settings were made for. Scale them to your own units.

Choosing an effect: [What do you want?](../start-here/what-do-you-want.md). Light and glow: [Light and glow](../start-here/genre-light-and-glow.md). Header: [sh4der_torch.h](../../include/sh4der_torch.h), source [sh4der_torch.c](../../src/sh4der_torch.c).

## What it does

The frame is the product of four factors:

`out = base x (1 + near(vertex)) x carve(r) x (1 + boost(r)) x (1 - reach(depth))`

- **Near.** A light added to each vertex, by its distance from the eye only. `sh4der_torch_near(dist2, k)` gives it. You add it where you light vertices. There is no cone maths here.
- **Carve.** A screen layer that multiplies the picture. It is 1 inside 0.9 of the radius. From 0.9 to 1.0 it feathers down, and outside the edge it is `SH4DER_TORCH_MUL_OUT` (0.35) at full strength. It darkens what the near light lit outside the spot.
- **Boost.** A screen layer that brightens the picture: it multiplies it by (1 + boost), so the hot centre reaches up to twice the picture's brightness. A soft corona falls off from the centre. The picture's own detail stays.
- **Reach.** `sh4der_torch_fog_bend` bends the fog table toward black with depth, so the lit world fades out with distance.

The circle is exact for a cone about the view axis. `sh4der_torch_radii` turns the focal length and the tangent of the edge angle into the circle's radii on screen.

The darkness gate reads the baked luminance near the eye, a low-passed average of the baked light. It does not read the picture. A gate that read the picture would darken it and feed back on itself.

The two layers are strips. The carve is 4 bands and the boost 5 bands, 9 strips of 34 vertices in all (306 vertices, 288 triangles). Keep a vertex buffer of `SH4DER_TORCH_VERTS` (306) entries. Each entry is 16 bytes, 4.9 KB in all. `sh4der_torch_draw` sends the strips by direct render in the translucent list. The carve blends as a multiply over the picture, and the boost brightens it. Both have fog off and no depth write.

## When to use it

- **Yes:** a flashlight, a miner's lamp or head lamps in a dark level.
- **Daylight is mostly safe.** The gate is off in daylight, so the carve darkens nothing. The boost still runs at the lamp's power, a mild lift. To draw nothing in daylight, skip both draws when `k` is 0, as the demo disc does.
- **No:** a light that must light the whole scene, with shadows. The effect only changes the screen and the nearby vertices.

## How to add it

### At load, after `pvr_init`

1. `sh4der_torch_headers(hdr);` with `pvr_poly_hdr_t hdr[2]`. `hdr[0]` is the carve, `hdr[1]` the boost.
2. `sh4der_torch_gate_reset(&gate);`.
3. `sh4der_torch_vert_t tv[SH4DER_TORCH_VERTS];` as a vertex buffer.
4. `tan_r = sh4der_torch_tan_of_cos2(0.8597f);`, the edge about 22 degrees off the view axis.

### Each frame

5. `power = sh4der_torch_power_step(power, on, dt);`. `on` is the switch, 1 or 0, and `dt` the frame time in seconds. The power rises and falls in a straight line.
6. `d = sh4der_torch_gate_step(&gate, lum, dt);`. `lum` is the baked luminance near the eye. `d` is 0 to 1, and it eases toward the switch.
7. `k = d * power;` is the carve's strength, and the near light's. The boost uses `power` alone, so it stays a little on in daylight (the header's rule). The demo disc scales the boost by `d` as well.
8. When you light the world's vertices, add `sh4der_torch_near(dist2, k)` to each vertex's light. `dist2` is the squared distance from the eye in world units. The demo disc adds it to red, and to green and blue times `SH4DER_TORCH_TINT_G` and `SH4DER_TORCH_TINT_B`.
9. Find the circle: `sh4der_torch_radii(focal, focal, tan_r, &rx, &ry);`. `focal` is the projection's focal length in pixels. The centre is the screen's middle. If the projection already scales x for 2X anti-aliasing, see Pitfalls.
10. In the translucent list, after the world and before the look's layers: `n = sh4der_torch_carve_mesh_to(tv, cx, cy, rx, ry, k, sh4der_torch_umax(cx, cy, rx, ry, 640.0f, 480.0f));`, then `sh4der_torch_draw(&hdr[0], tv, n, z);`.
11. `n = sh4der_torch_boost_mesh(tv, cx, cy, rx, ry, power);`, then `sh4der_torch_draw(&hdr[1], tv, n, z + 0.25f);`.
12. Give both layers a depth `z` below the look's layers.

Optional: `sh4der_torch_dark(lum)` gives 1 in a dark place and 0 in daylight, easing between `SH4DER_TORCH_DARK_LO` and `SH4DER_TORCH_DARK_HI`. Multiply `k` by it, so the carve fades with the light of the place. The header's recommended settings do this. The demo disc uses the gate alone.

Reach, optional: for each fog table entry `i`, `depth = sh4der_torch_entry_depth(i, far_depth);`, then `table[i] = sh4der_torch_fog_bend(table[i], depth, k);`. The bend is exact for black fog only; a tinted fog is not covered.

### Code sketch

```c
#include <kos.h>
#include "sh4der_torch.h"

#define SCR_W 640.0f
#define SCR_H 480.0f

static pvr_poly_hdr_t hdr[2];
static sh4der_torch_gate_t gate;
static sh4der_torch_vert_t tv[SH4DER_TORCH_VERTS];
static float tan_r, power;

void torch_load(void) {                        /* after pvr_init */
    sh4der_torch_headers(hdr);
    sh4der_torch_gate_reset(&gate);
    tan_r = sh4der_torch_tan_of_cos2(0.8597f); /* the edge about 22 degrees off the view axis */
    power = 0.0f;
}

/* lum: baked luminance near the eye. on: the switch. focal: the projection's focal length in pixels. */
void torch_layers(float lum, int on, float dt, float focal, float z) {
    const float cx = SCR_W * 0.5f, cy = SCR_H * 0.5f;
    float rx, ry, k;
    unsigned n;

    power = sh4der_torch_power_step(power, on, dt);
    k = sh4der_torch_gate_step(&gate, lum, dt) * power;
    sh4der_torch_radii(focal, focal, tan_r, &rx, &ry);

    /* inside the translucent list, after the world */
    n = sh4der_torch_carve_mesh_to(tv, cx, cy, rx, ry, k, sh4der_torch_umax(cx, cy, rx, ry, SCR_W, SCR_H));
    sh4der_torch_draw(&hdr[0], tv, n, z);
    n = sh4der_torch_boost_mesh(tv, cx, cy, rx, ry, power);
    sh4der_torch_draw(&hdr[1], tv, n, z + 0.25f);
}
```

## Settings that matter

The header's default values, from the README's "Torch tuning" table.

| Macro | Default | What it does |
|---|---|---|
| `SH4DER_TORCH_ON_LO` | 0.12 | The gate switches on below this baked luminance. |
| `SH4DER_TORCH_OFF_HI` | 0.22 | The gate switches off above this. Between the two it holds. |
| `SH4DER_TORCH_GATE_UP_S` | 0.4 | Time constant of the gate toward on, in seconds. |
| `SH4DER_TORCH_GATE_DOWN_S` | 1.0 | Time constant of the gate toward off, in seconds. |
| `SH4DER_TORCH_DARK_LO` | 0.30 | Baked luminance up to which the carve is full (with `sh4der_torch_dark`). |
| `SH4DER_TORCH_DARK_HI` | 0.80 | Baked luminance from which there is no carve. Keep `DARK_LO` below it. |
| `SH4DER_TORCH_RISE_S` | 0.2 | Power: seconds to full. |
| `SH4DER_TORCH_FALL_S` | 0.8 | Power: seconds to none. |
| `SH4DER_TORCH_NEAR_K` | 0.425 | The near light at the eye, times the gate and the power. |
| `SH4DER_TORCH_NEAR_WU` | 7.0 | The near light's reach, in world units. |
| `SH4DER_TORCH_FOG_NEAR` | 2.0 | The reach fade starts at this depth, in world units. |
| `SH4DER_TORCH_FOG_FAR` | 6.0 | The reach is fully black at this depth, in world units. |
| `SH4DER_TORCH_UMAX` | 1.6 | How far the carve reaches, as a share of the edge radius. |
| `SH4DER_TORCH_EDGE_IN` | 0.9 | The carve starts at this share of the edge radius. |
| `SH4DER_TORCH_EDGE_OUT` | 1.0 | The carve is full at this share (the edge). |
| `SH4DER_TORCH_MUL_OUT` | 0.35 | The carve's level outside the edge, at full darkness. |
| `SH4DER_TORCH_BOOST` | 0.6 | The core boost at the centre. |
| `SH4DER_TORCH_HOT` | 0.4 | An extra hot centre, which fades to 0 at `HOT_U`. |
| `SH4DER_TORCH_HOT_U` | 0.2 | How far the hot centre reaches, as a share of the edge. |
| `SH4DER_TORCH_TINT_G` | 0.96 | Green share of the boost. |
| `SH4DER_TORCH_TINT_B` | 0.88 | Blue share of the boost. |

The structure is fixed: `SH4DER_TORCH_SPOKES` must stay 16 (the unit circle in `sh4der_torch.c` has 16), `SH4DER_TORCH_RINGS` 5 are the boost bands, `SH4DER_TORCH_BANDS` 4 are the carve bands, and `SH4DER_TORCH_VERTS` is their vertex count.

The header's recommended settings differ from these defaults in four places: the near light's radius (6.0 world units against 7.0), its strength (0.85 against `SH4DER_TORCH_NEAR_K` 0.425), the reach (5.0 against `SH4DER_TORCH_FOG_FAR` 6.0), and the tints (green 0.94 and blue 0.82 against 0.96 and 0.88).

## Pitfalls

- **Anti-aliasing 2X.** The PVR then draws twice the width, and the scaler halves it. Vertex x is in the wide space. Scale x exactly once: in the centre `cx`, in the x scale given to `sh4der_torch_radii` (its `sx`), and in the width given to `sh4der_torch_umax`. Leave y alone. If the projection's x scale already holds the factor, do not scale again. Twice puts the spot on the right edge as an oval.
- **Gate from baked light only.** A gate that reads the picture feeds the carve back into itself.
- **Zero-area triangles.** The first boost band starts at the centre, so every other triangle of it has two vertices on the centre and no area. `sh4der_torch_draw` sends every vertex as it is. `sh4der_guard.h` explains that a real Dreamcast draws a triangle with no area as a line of pixels. If that shows, send your own strips and drop the triangles with `sh4der_tri_area_ok`.
- **Units.** `SH4DER_TORCH_NEAR_WU`, `FOG_NEAR` and `FOG_FAR` are in world units. Scale them to your units.
- **Vertex light only.** The near light changes the lighting of vertices you light. A wall you do not light per vertex gets none.
- **Translucent list first.** `sh4der_torch_draw` sends direct render. Call it inside the translucent list, between `pvr_list_begin` and `pvr_list_finish`.

## Related

- [Normal map [normalmap]](normalmap.md): relief lit by a moving torch.
- [Exposure and grade [look]](look.md): hold the eye while the torch is lit, and keep the look's layers above the torch.
- [Send checks [guard]](guard.md): the zero-area test and the other send checks.
- [Light and glow guide](../start-here/genre-light-and-glow.md).
