---
title: "Glowing tubes [blade]"
tags: [effect, blade, glow, vertex-colour]
updated: 2026-12-06
sources: [include/sh4der_blade.h, src/sh4der_blade.c, README.md "The blade effect", 'AGENTS.md "Call order: blade"']
---
# Glowing tubes [blade]

**What you will learn:** how to make a blade, rod or tube look filled with moving light, using only the colours of its vertices.
**For:** a programmer adding an energy sword, a magic staff, a neon tube or an engine's flame to a model.

## What it is

This effect makes a blade look as if light is moving inside it. Thin tubes of light circle round the blade's middle line. A dark knot (the blocker) slides along the blade on a spiral. The whole glow slowly gets brighter and dimmer, like breathing.

The library does this with nothing but vertex colours. For each corner of the mesh (a vertex) it works out a brightness from 0 to 1. You then draw the mesh with no texture, and with its colour added on top of what is already on screen (additive blending), so it looks like light rather than paint.

**What it looks like:** bright streaks that swirl inside a see-through blade, a darker knot that travels from the hilt to the tip, and a slow pulse over the whole thing. The animation is a loop that closes exactly, so it repeats with no jump.

## The variants

| Variant | What it does |
|---|---|
| **Default** (`sh4der_blade_params_default`) | Two tubes, one blocker that darkens, and a pulse. This is the coloured energy blade. |
| **White** (`sh4der_blade_params_white`) | The default with a brighter glow (base 0.80, amp 0.20) and a brighter floor (0.75), and a blocker that brightens at its core instead of darkening. Draw it with a white colour ramp (`sh4der_blade_argb_ramp`). Never draw it with one flat colour, or it becomes a plain silhouette. |
| **Ramp colour** (`sh4der_blade_argb_ramp`) | Instead of one colour times the brightness, each vertex blends from an edge colour to a core colour as it gets brighter (for example orange at the edge and white in the core). |
| **Ripples** (`ripple_freq`, `ripple_depth` in the params) | Bands of light that travel along the blade, one ripple per pulse. Off by default (`ripple_depth` 0). |

## Try this first

1. At load, fill the settings with their defaults: `sh4der_blade_params_default(&params);`
2. Every frame, for each blade: `sh4der_blade_prepare(&frame, &params, tick + 57 * index, 1.0f);`. Here `tick` is the blade's own tick counter, which counts 30 times a second (it is not a frame counter). `index` is the object's number. Adding 57 times the index gives each blade a different start, so a group of blades does not pulse together.
3. Work out the vertex colours: `sh4der_blade_argb(&frame, rgb, 255, xyz, xyz_stride, argb_out, argb_stride, count);`. `rgb` is the average colour of the blade's texture, scaled so its brightest channel is 1.
4. Draw those vertices with no texture and additive blending.

Header: [include/sh4der_blade.h](../../include/sh4der_blade.h).

## How to add it

1. **Pick the vertices.** Choose the parts of the model that should glow (its material groups, sometimes called shaders). Their positions must be in the blade's own space, with x running along the blade. A blade attached to a model can use the space of the model node it hangs from, so it needs no bone of its own. `params.axis` is the (y, z) position of the blade's middle line in that space.
2. **Load the settings.** Call `sh4der_blade_params_default(&params)` or `sh4der_blade_params_white(&params)`, then change any fields you want from your own table. `sh4der_blade_params_valid(&params)` returns 1 when the settings will be accepted.
3. **Once per blade, every frame,** call `int ok = sh4der_blade_prepare(&frame, &params, tick, fade);`. The `frame` it fills holds everything the colour calls need for this frame.
   - `tick` is the blade's tick counter (30 per second) plus this blade's own offset. The length of one loop is counted in ticks.
   - `fade` runs from 0 to 1. Use 1 for a fully visible blade, or 1 minus a cloak level for a blade that is fading out.
   - It returns 0 when the settings are bad. The frame is then dark: every brightness is 0 and the light level is 0.
4. **Work out the colours** with one of these calls:
   - `sh4der_blade_argb(&frame, rgb, a, xyz, xyz_stride, out, out_stride, count)` writes packed 32-bit colours (alpha, red, green, blue): `rgb` (0 to 1 each) times the brightness, with alpha `a`.
   - `sh4der_blade_argb_ramp(&frame, edge, core, a, xyz, xyz_stride, out, out_stride, count)` writes the edge-to-core colour blend.
   - `sh4der_blade_shade(&frame, xyz, xyz_stride, out, count)` writes one float brightness per vertex, if you pack colours yourself.
   - `sh4der_blade_intensity(&frame, x, y, z)` gives the brightness of one vertex, for your own loop.

   A stride is the distance in bytes from one vertex's data to the next.
5. **Draw** the vertices with no texture (or with the texture multiplied by the colour), additive, with the depth test on.
6. **Light the scene.** `frame.light` is how bright a point light at the blade should be, with the fade already included. Use it for a light the blade casts on the things round it.

## Settings

Defaults from the header (README "Blade tuning"):

| Macro | Value | What it does |
|---|---|---|
| `SH4DER_BLADE_PERIOD` | 192 | Ticks in one loop |
| `SH4DER_BLADE_PULSES` | 2 | Glow pulses per loop |
| `SH4DER_BLADE_GLOW_BASE` | 0.55 | Glow at the bottom of a pulse |
| `SH4DER_BLADE_GLOW_AMP` | 0.45 | Glow added at the top of a pulse |
| `SH4DER_BLADE_FLOOR` | 0.40 | How much glow is left where no tube passes |
| `SH4DER_BLADE_LIGHT_SWING` | 0.15 | How much the point light dips at the bottom of a pulse |
| `SH4DER_BLADE_MIN_GLOW` | 0.25 | The lowest glow a pulse reaches |
| `SH4DER_BLADE_AXIS_Z` | 0.008 | Height of the middle line |
| `SH4DER_BLADE_A_RHO` / `_A_INNER` / `_A_OUTER` | 0.055 / 0.012 / 0.035 | Tube A: radius of its circle round the middle line, its bright core, its outer edge |
| `SH4DER_BLADE_B_RHO` / `_B_INNER` / `_B_OUTER` | 0.040 / 0.010 / 0.028 | Tube B: radius of its circle, its core, its outer edge |
| `SH4DER_BLADE_B_WEIGHT` | 0.6 | Tube B brightness |
| `SH4DER_BLADE_B_PHASE` | 0.25 | Where tube B starts, in turns |
| `SH4DER_BLADE_K_X0` / `_K_X1` | -0.10 / 0.40 | Where the blocker starts and ends along the blade |
| `SH4DER_BLADE_K_RHO` / `_K_INNER` / `_K_OUTER` | 0.030 / 0.020 / 0.055 | Blocker: radius of its spiral, its core, its outer edge |
| `SH4DER_BLADE_K_DEPTH` | 0.85 | How much light the blocker's core takes away |
| `SH4DER_BLADE_K_PASSES` | 2 | Times the blocker travels along the blade per loop |
| `SH4DER_BLADE_FADE_X0` / `_FADE_X1` | -0.065 / 0.0 | The blade fades in from its base to here, so there is no hard edge at the hilt |

The white preset changes these: `SH4DER_BLADE_WHITE_GLOW_BASE` 0.80, `_WHITE_GLOW_AMP` 0.20, `_WHITE_FLOOR` 0.75, and `_WHITE_K_DEPTH` -0.6 (a negative depth makes the blocker brighten).

## Pitfalls

- **If `sh4der_blade_prepare` returns 0, the settings are bad.** Check them with `sh4der_blade_params_valid`. If the blade is dark but the call returned 1, either the fade is 0 (a cloaked blade), or you are looking at the blade's base, which fades in from `SH4DER_BLADE_FADE_X0` to `SH4DER_BLADE_FADE_X1`.
- **`turns`, `passes` and `pulses` are whole numbers by type,** so a loop always closes exactly (they are integer fields in `sh4der_blade.h` and `sh4der_core.h`).
- **Give each blade its own offset** (57 times its index), or a row of blades will pulse in step.
- **Strides are in bytes and must be a multiple of 4.** A 4-byte write to an address that is not a multiple of 4 crashes a real console.
- **Wrong space, no swirl.** The vertices must have x along the blade. In any other space the tubes miss them.
- `tube_count` can be 0 to `SH4DER_TUBE_MAX` and `blocker_count` 0 to `SH4DER_BLOCKER_MAX` (both in `sh4der_core.h`).

## See also

- [Mesh bloom](bloom.md): the soft glow round the blade, fed by the same `frame`.
- [Shared parts](core.md): the glowing tube shape, the blocker (a moving shape that cuts the tube's glow as it passes) and the feather (the soft edge that fades a shape out instead of ending it sharply).
- [Send checks](guard.md).
- [Glossary](../glossary.md): the Dreamcast words used on these pages.
- [What do you want to make?](../start-here/what-do-you-want.md)
