---
title: "Screen spotlight [torch]: how to add a flashlight with no light source"
tags: [effect, torch, post]
updated: 2026-12-06
sources: [include/sh4der_torch.h, src/sh4der_torch.c, include/sh4der_guard.h, README.md "The torch effect", README.md "Torch tuning", demo/main.c, demo/torchwalk_ab.c, test/torch_test.c]
---
# Screen spotlight [torch]: how to add a flashlight with no light source

![A dark floor lit by a flashlight spot](../images/torch.png)

**What you will learn:** how the four parts of the flashlight fit together, how the darkness gate and the power ramp switch it on and off, the calls that build its two screen layers, and the trap with anti-aliasing (edge smoothing).
**For:** a programmer adding a first-person flashlight, a miner's lamp or a vehicle's head lamps to a dark level.

> **In plain words.** A flashlight with no real light in the scene. A round patch of the screen stays bright, with a hot middle. The dark outside the circle is pushed darker, and the lit area fades with distance, so far walls fade to black. The effect switches on in dark places and off in daylight. It has two thresholds, one to switch on and one to switch off. Between them it holds whatever state it is in, so it does not flicker at the edge. It is two screen layers, plus a little light added to the nearby corners of the world's triangles (its vertices). It uses no texture and no video memory.

## Try this first

Start from these values, which are the header's defaults.

1. At load, call `sh4der_torch_headers(hdr)` to make the headers for the two layers, call `sh4der_torch_gate_reset(&gate)`, and set `tan_r = sh4der_torch_tan_of_cos2(0.8597f)`. `tan_r` holds the tangent of the edge angle, and this value puts the edge of the circle about 22 degrees off the straight-ahead line of the view.
2. The switch is the darkness gate. It turns on when the baked luminance (the brightness of the light stored with the level) is below `SH4DER_TORCH_ON_LO` (0.12), and it turns off when that brightness is above `SH4DER_TORCH_OFF_HI` (0.22).
3. Optional: multiply the strength `k` by `sh4der_torch_dark(lum)`. This is full up to `SH4DER_TORCH_DARK_LO` (0.30) and gives none from `SH4DER_TORCH_DARK_HI` (0.80) on.
4. The near light reaches `SH4DER_TORCH_NEAR_WU` (7.0 world units).
5. The reach: the fog fades from `SH4DER_TORCH_FOG_NEAR` (2.0) to `SH4DER_TORCH_FOG_FAR` (6.0) world units.
6. The power is the lamp's ramp. It takes `SH4DER_TORCH_RISE_S` (0.2 seconds) to come on fully, and `SH4DER_TORCH_FALL_S` (0.8 seconds) to go off completely.
7. How far the carve reaches (the darkening outside the circle): `SH4DER_TORCH_UMAX` (1.6), or call `sh4der_torch_umax` for your own screen so that the corners are covered.

One world unit is about 3 metres. That is the scale the header's settings were made for, so scale the distances to your own units.

Choosing an effect: [What do you want?](../start-here/what-do-you-want.md). Light and glow: [Light and glow](../start-here/genre-light-and-glow.md). Header: [sh4der_torch.h](../../include/sh4der_torch.h), source [sh4der_torch.c](../../src/sh4der_torch.c).

## What it does

The picture on screen is worked out from four factors, multiplied together:

`out = base x (1 + near(vertex)) x carve(r) x (1 + boost(r)) x (1 - reach(depth))`

- **Near.** A light added to each vertex, based only on its distance from the eye. `sh4der_torch_near(dist2, k)` gives that light. You add it where you light the vertices. There is no cone calculation here.
- **Carve.** A screen layer that multiplies the picture, so it darkens what it covers. It is 1 inside 0.9 of the radius. From 0.9 to 1.0 of the radius it fades down, and outside the edge it is `SH4DER_TORCH_MUL_OUT` (0.35) at full strength. Its job is to darken what the near light lit outside the spot.
- **Boost.** A screen layer that brightens the picture. It multiplies the picture by (1 + boost), so the hot centre reaches up to twice the picture's brightness. A soft glow (a corona) falls away from the centre. The picture's own detail stays.
- **Reach.** `sh4der_torch_fog_bend` bends the fog table toward black as depth grows, so the lit world fades out with distance. The fog table is the chip's lookup table that gives the fog for each depth.

The circle is exact for a cone of light centred on the view's straight-ahead line. `sh4der_torch_radii` works out the circle's two radii on screen, from the focal length (in pixels) and the tangent of the edge angle.

The darkness gate reads the baked light near the eye. It takes a smoothed average of that light, one that ignores quick changes, and it does not read the picture. A gate that read the picture would darken it, and the darkening would feed back into the gate.

The two layers are strips, which are bands of triangles that join end to end. The carve has 4 bands and the boost has 5, which makes 9 strips of 34 vertices: 306 vertices and 288 triangles in all. Keep a vertex buffer with `SH4DER_TORCH_VERTS` (306) entries. Each entry is 16 bytes, so the buffer is 4.9 KB. `sh4der_torch_draw` sends the strips by direct render (straight to the chip) in the translucent list. The carve blends by multiplying over the picture, and the boost brightens it. Both turn fog off and do not write depth (the record of how far away each pixel is).

## When to use it

- **Yes:** a flashlight, a miner's lamp or head lamps in a dark level.
- **Daylight is mostly safe.** The gate is off in daylight, so the carve darkens nothing. The boost still runs at the lamp's power, which gives a mild lift. To draw nothing in daylight, skip both draws when `k` is 0, as the demo disc does (`demo/main.c`).
- **No:** a light that must light the whole scene, with shadows. The effect only changes the screen and the nearby vertices.

## How to add it

### At load, after `pvr_init`

1. Call `sh4der_torch_headers(hdr);`, where `hdr` is a `pvr_poly_hdr_t hdr[2]`. `hdr[0]` is the carve's header, and `hdr[1]` is the boost's.
2. Call `sh4der_torch_gate_reset(&gate);`.
3. Make `sh4der_torch_vert_t tv[SH4DER_TORCH_VERTS];` as the vertex buffer.
4. Set `tan_r = sh4der_torch_tan_of_cos2(0.8597f);`. That puts the edge about 22 degrees off the straight-ahead line of the view.

### Each frame

5. Call `power = sh4der_torch_power_step(power, on, dt);`. `on` is the switch, 1 or 0, and `dt` is the time since the last frame, in seconds. The power rises and falls in a straight line.
6. Call `d = sh4der_torch_gate_step(&gate, lum, dt);`. `lum` is the baked light's brightness near the eye. `d` runs from 0 to 1 and eases toward the switch.
7. `k = d * power;` is the strength of the carve and of the near light. The boost uses `power` alone, so it stays a little on in daylight (the header's rule). The demo disc also scales the boost by `d`.
8. When you light the world's vertices, add `sh4der_torch_near(dist2, k)` to each vertex's light. `dist2` is the squared distance from the eye to the vertex, in world units. The demo disc adds it to red, and adds it to green and blue multiplied by `SH4DER_TORCH_TINT_G` and `SH4DER_TORCH_TINT_B`.
9. Work out the circle with `sh4der_torch_radii(focal, focal, tan_r, &rx, &ry);`. `focal` is the projection's focal length in pixels. The centre of the circle is the middle of the screen. If the projection already stretches x for 2X anti-aliasing, see Pitfalls.
10. In the translucent list, after the world and before the layers of the exposure and grade effect ([Exposure and grade [look]](look.md)), build the carve with `n = sh4der_torch_carve_mesh_to(tv, cx, cy, rx, ry, k, sh4der_torch_umax(cx, cy, rx, ry, 640.0f, 480.0f));`. Then draw it with `sh4der_torch_draw(&hdr[0], tv, n, z);`.
11. Build the boost the same way: `n = sh4der_torch_boost_mesh(tv, cx, cy, rx, ry, power);`. Then draw it with `sh4der_torch_draw(&hdr[1], tv, n, z + 0.25f);`.
12. Give both layers a depth `z` below the look's layers.

Optional: `sh4der_torch_dark(lum)` gives 1 in a dark place and 0 in daylight, easing between `SH4DER_TORCH_DARK_LO` and `SH4DER_TORCH_DARK_HI`. Multiply `k` by it, so the carve fades with the light of the place. The header's recommended settings do this. The demo disc uses the gate alone.

Reach (optional): for each entry `i` of the fog table, call `depth = sh4der_torch_entry_depth(i, far_depth);`, then `table[i] = sh4der_torch_fog_bend(table[i], depth, k);`. The bend is exact only for black fog. A tinted fog is not covered.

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
    tan_r = sh4der_torch_tan_of_cos2(0.8597f); /* the edge about 22 degrees off the straight-ahead line */
    power = 0.0f;
}

/* lum: the baked light's brightness near the eye. on: the switch. focal: the projection's focal length in pixels. */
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
| `SH4DER_TORCH_ON_LO` | 0.12 | The gate switches on when the baked light is below this level. |
| `SH4DER_TORCH_OFF_HI` | 0.22 | The gate switches off when the baked light is above this level. Between the two levels it keeps its state. |
| `SH4DER_TORCH_GATE_UP_S` | 0.4 | How long the gate takes to ease toward on, as a time constant in seconds. |
| `SH4DER_TORCH_GATE_DOWN_S` | 1.0 | How long the gate takes to ease toward off, as a time constant in seconds. |
| `SH4DER_TORCH_DARK_LO` | 0.30 | Up to this baked light level the carve is full (used with `sh4der_torch_dark`). |
| `SH4DER_TORCH_DARK_HI` | 0.80 | From this baked light level up, there is no carve. Keep `DARK_LO` below it. |
| `SH4DER_TORCH_RISE_S` | 0.2 | Seconds for the power to rise to full. |
| `SH4DER_TORCH_FALL_S` | 0.8 | Seconds for the power to fall to nothing. |
| `SH4DER_TORCH_NEAR_K` | 0.425 | The near light's strength at the eye, multiplied by the gate and the power. |
| `SH4DER_TORCH_NEAR_WU` | 7.0 | How far the near light reaches, in world units. |
| `SH4DER_TORCH_FOG_NEAR` | 2.0 | The fade of the reach starts at this depth, in world units. |
| `SH4DER_TORCH_FOG_FAR` | 6.0 | The reach is fully black at this depth, in world units. |
| `SH4DER_TORCH_UMAX` | 1.6 | How far the carve reaches, as a share of the edge radius. |
| `SH4DER_TORCH_EDGE_IN` | 0.9 | The carve starts at this share of the edge radius. |
| `SH4DER_TORCH_EDGE_OUT` | 1.0 | The carve is full at this share (the edge). |
| `SH4DER_TORCH_MUL_OUT` | 0.35 | The carve's level outside the edge, at full darkness. |
| `SH4DER_TORCH_BOOST` | 0.6 | The core boost at the centre. |
| `SH4DER_TORCH_HOT` | 0.4 | An extra hot centre, which fades to 0 at `SH4DER_TORCH_HOT_U`. |
| `SH4DER_TORCH_HOT_U` | 0.2 | How far the hot centre reaches, as a share of the edge. |
| `SH4DER_TORCH_TINT_G` | 0.96 | The share of the boost that green gets. |
| `SH4DER_TORCH_TINT_B` | 0.88 | The share of the boost that blue gets. |

The shape is fixed. `SH4DER_TORCH_SPOKES` must stay 16 (the lines that run out from the centre; the unit circle in `sh4der_torch.c` has 16). `SH4DER_TORCH_RINGS` (5) are the boost's bands, `SH4DER_TORCH_BANDS` (4) are the carve's bands, and `SH4DER_TORCH_VERTS` is the number of vertices they make.

The header's recommended settings differ from these defaults in four places: the near light's radius (6.0 world units, against 7.0), its strength (0.85, against `SH4DER_TORCH_NEAR_K` at 0.425), the reach (5.0, against `SH4DER_TORCH_FOG_FAR` at 6.0), and the tints (green 0.94 and blue 0.82, against 0.96 and 0.88).

## Pitfalls

- **Anti-aliasing 2X.** The PVR (the Dreamcast's graphics chip, see the [glossary](../glossary.md)) then draws twice as wide (1280 pixels for a 640 screen), and the scaler (the part that squeezes that wide picture back down to the screen's width on its way out) halves it. Vertex x values are in that wide space, so they are twice the screen's width. Scale x exactly once: in the centre `cx`, in the x scale given to `sh4der_torch_radii` (its `sx`), and in the width given to `sh4der_torch_umax`. Leave y alone. If the projection's x scale already includes the factor, do not scale again. Scaling twice puts the spot on the right edge as an oval.
- **Gate from baked light only.** A gate that reads the picture feeds the carve back into itself.
- **Triangles with no area.** The first boost band starts at the centre, so every other triangle in it has two corners on the centre and no area. `sh4der_torch_draw` sends every vertex as it is. `sh4der_guard.h` explains that a real Dreamcast draws a triangle with no area as a line of pixels. If that shows, send your own strips and drop the triangles with `sh4der_tri_area_ok`.
- **Units.** `SH4DER_TORCH_NEAR_WU`, `SH4DER_TORCH_FOG_NEAR` and `SH4DER_TORCH_FOG_FAR` are in world units. Scale them to your own units.
- **Vertex light only.** The near light changes only the vertices you light. A wall that is not lit per vertex gets none.
- **Call it in the translucent list.** `sh4der_torch_draw` sends direct render. Call it between `pvr_list_begin` and `pvr_list_finish` for the translucent list.

## Related

- [Normal map [normalmap]](normalmap.md): relief lit by a moving torch.
- [Exposure and grade [look]](look.md): hold the eye's exposure still while the torch is lit, and keep the look's layers above the torch.
- [Send checks [guard]](guard.md): the no-area test and the other send checks.
- [Light and glow guide](../start-here/genre-light-and-glow.md).
