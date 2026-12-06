---
title: "Glowing tubes [blade]"
tags: [effect, blade, glow, vertex-colour]
updated: 2026-12-06
sources: [include/sh4der_blade.h, src/sh4der_blade.c, README.md "The blade effect", 'AGENTS.md "Call order: blade"']
---
# Glowing tubes [blade]

**What you will learn:** how to make a blade, rod or tube look filled with moving light, using only its vertex colours.
**For:** a programmer adding an energy sword, a magic staff, a neon tube or an engine's flame to a model.

## What it is

The blade glows with light that moves. Thin tubes of light circle round the blade's middle line, a dark knot (the blocker) slides along it on a spiral, and the whole glow breathes brighter and dimmer. For each corner of the mesh (a vertex) the library works out a brightness from 0 to 1. You draw the mesh with no texture and its colour added to the picture, so it looks like light.

**What it looks like:** bright streaks that swirl inside a see-through blade, a darker knot that travels from the hilt to the tip, and a slow pulse over the whole thing. One loop closes exactly, so it repeats with no jump.

## The variants

| Variant | What it does |
|---|---|
| **Default** (`sh4der_blade_params_default`) | Two tubes, one blocker that darkens, a pulse. The coloured energy blade. |
| **White** (`sh4der_blade_params_white`) | The default with a brighter glow (base 0.80, amp 0.20) and floor (0.75), and a blocker that brightens at its core. Draw it with a white ramp (`sh4der_blade_argb_ramp`), never a flat silhouette. |
| **Ramp colour** (`sh4der_blade_argb_ramp`) | Instead of one colour times the brightness, each vertex mixes from an edge colour to a core colour as it gets brighter (for example orange at the edge, white in the core). |
| **Ripples** (`ripple_freq`, `ripple_depth` in the params) | Bands of light that travel along the blade, one ripple a pulse. Off by default (`ripple_depth` 0). |

## Try this first

1. At load: `sh4der_blade_params_default(&params);`
2. Each frame, for each blade: `sh4der_blade_prepare(&frame, &params, tick + 57 * index, 1.0f);` where `tick` is the blade's tick counter (30 Hz, not a frame counter) and `index` is the object's number, so a group of blades does not pulse together.
3. `sh4der_blade_argb(&frame, rgb, 255, xyz, xyz_stride, argb_out, argb_stride, count);` with `rgb` the colour of the blade group's texture (brightest channel 1).
4. Draw the group untextured and additive with those colours.

Header: [include/sh4der_blade.h](../../include/sh4der_blade.h).

## How to add it

1. **Pick the vertices.** Choose the material groups (shaders) that should glow. Their positions must be in the blade's own space, with x along the blade. A blade on a model can pass its node's space, so it needs no bone of its own. `params.axis` is the (y, z) of the middle line.
2. **Load the tuning.** `sh4der_blade_params_default(&params)` or `sh4der_blade_params_white(&params)`, then change fields in your own table. `sh4der_blade_params_valid(&params)` returns 1 when they will be accepted.
3. **Once per blade per frame:** `int ok = sh4der_blade_prepare(&frame, &params, tick, fade);`
   - `tick`: the blade's tick counter at 30 Hz plus this blade's phase. The period runs in ticks.
   - `fade`: 0 to 1, 1 for a fully visible blade (1 minus a cloak level).
   - It returns 0 on bad params and leaves a dark frame (every brightness 0, light 0).
4. **The colours**, one of:
   - `sh4der_blade_argb(&frame, rgb, a, xyz, xyz_stride, out, out_stride, count)`: packed ARGB, `rgb` 0 to 1 times the brightness, alpha `a`.
   - `sh4der_blade_argb_ramp(&frame, edge, core, a, xyz, xyz_stride, out, out_stride, count)`: the edge-to-core colour mix.
   - `sh4der_blade_shade(&frame, xyz, xyz_stride, out, count)`: one float brightness a vertex, for your own packing.
   - `sh4der_blade_intensity(&frame, x, y, z)`: one vertex, inline, for your own loop.
   Strides are in bytes.
5. **Draw** the group untextured (or textured times the colour), additive, depth tested.
6. **Light:** `frame.light` is the matching point-light level for this blade, fade included. Feed it to a light the blade casts on the scene.

## Settings

Defaults from the header (README "Blade tuning"):

| Macro | Value | What it does |
|---|---|---|
| `SH4DER_BLADE_PERIOD` | 192 | Ticks in one loop |
| `SH4DER_BLADE_PULSES` | 2 | Glow pulses a loop |
| `SH4DER_BLADE_GLOW_BASE` | 0.55 | Glow at the bottom of a pulse |
| `SH4DER_BLADE_GLOW_AMP` | 0.45 | Glow added at the top of a pulse |
| `SH4DER_BLADE_FLOOR` | 0.40 | Share of the glow away from every tube |
| `SH4DER_BLADE_LIGHT_SWING` | 0.15 | How much the point light dips at the bottom of a pulse |
| `SH4DER_BLADE_MIN_GLOW` | 0.25 | The lowest glow a pulse reaches |
| `SH4DER_BLADE_AXIS_Z` | 0.008 | Height of the middle line |
| `SH4DER_BLADE_A_RHO` / `_A_INNER` / `_A_OUTER` | 0.055 / 0.012 / 0.035 | Tube A: orbit radius, core, outer edge |
| `SH4DER_BLADE_B_RHO` / `_B_INNER` / `_B_OUTER` | 0.040 / 0.010 / 0.028 | Tube B: orbit radius, core, outer edge |
| `SH4DER_BLADE_B_WEIGHT` | 0.6 | Tube B brightness |
| `SH4DER_BLADE_B_PHASE` | 0.25 | Tube B start, in turns |
| `SH4DER_BLADE_K_X0` / `_K_X1` | -0.10 / 0.40 | Where the blocker starts and ends along the blade |
| `SH4DER_BLADE_K_RHO` / `_K_INNER` / `_K_OUTER` | 0.030 / 0.020 / 0.055 | Blocker spiral radius, core, outer edge |
| `SH4DER_BLADE_K_DEPTH` | 0.85 | Light the blocker's core takes away |
| `SH4DER_BLADE_K_PASSES` | 2 | Blocker passes a loop |
| `SH4DER_BLADE_FADE_X0` / `_FADE_X1` | -0.065 / 0.0 | The blade fades in from its base to here (no hard edge at the hilt) |

The white preset changes: `SH4DER_BLADE_WHITE_GLOW_BASE` 0.80, `_WHITE_GLOW_AMP` 0.20, `_WHITE_FLOOR` 0.75, `_WHITE_K_DEPTH` -0.6 (the blocker brightens).

## Pitfalls

- **`sh4der_blade_prepare` returned 0 means bad params.** Check with `sh4der_blade_params_valid`. A dark blade with a return of 1 is a fade of 0 (a cloaked blade), or the blade's base, which fades in from `SH4DER_BLADE_FADE_X0` to `SH4DER_BLADE_FADE_X1`.
- **`turns`, `passes` and `pulses` are whole numbers by type**, so a period closes exactly (the integer fields of `sh4der_blade.h` and `sh4der_core.h`).
- **Give each blade its own phase** (57 times its index), or a row of them pulse in step.
- **Strides are in bytes and a multiple of 4.** An unaligned 4-byte write stops a real console.
- **Wrong space, no swirl.** The vertices must have x along the blade; in another space the tubes miss them.
- `tube_count` is 0 to `SH4DER_TUBE_MAX` and `blocker_count` 0 to `SH4DER_BLOCKER_MAX` (in `sh4der_core.h`).

## See also

- [Mesh bloom](bloom.md): the soft glow round the blade, fed by the same frame.
- [Shared parts](core.md): the tube, the blocker and the feather.
- [Send checks](guard.md).
- [What do you want to make?](../start-here/what-do-you-want.md)
