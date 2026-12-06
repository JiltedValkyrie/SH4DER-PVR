---
title: "Shared parts (core)"
tags: [effect, core]
updated: 2026-12-06
sources: [include/sh4der_core.h, src/sh4der_core.c, README.md "The core (shared parts)", README.md "Shared tuning"]
---
# Shared parts (core)

**What you will learn:** what the shared parts in `sh4der_core.h` are (most effects include this header), and how to call them yourself.
**For:** a programmer using any effect, or building a new effect from the shared pieces.

## What it is

This is the shared toolbox the other effects use. Nothing here draws anything on its own: it is maths only and never talks to the graphics chip (the PVR; see the [glossary](../glossary.md)). Use it when you write your own effect, so you do not have to write these pieces again.

## The parts

| Part | What it does |
|---|---|
| **Feather** | A soft fade at the edge of a shape, so it does not end in a hard line. It comes from the soft character shadows ([sh4dow](sh4dow.md)), and every effect that fades at an edge uses it. |
| **Tube and blocker** (`sh4der_tube_t`, `sh4der_blocker_t`) | The shapes the glowing blade effect ([blade](blade.md)) uses: a tube is a band of light, and a blocker is a soft ball that slides along it. |
| **Breath tracker** (`sh4der_breath_t`) | Turns a body's chest movement into a number from 0 (breathing out) to 1 (breathing in), for the hologram effect ([holo](holo.md)). |
| **Glint** (`sh4der_glint`) | How bright a small flare on a light is, by its depth from the camera: full when close, gone when far. |
| **Colour ramp** (`sh4der_ramp_colours`) | Makes two colours, an EDGE colour (the outer, deeply coloured part of a glow) and a CORE colour (its hot, nearly white centre), from a texture's average colour. |
| **Helpers around the SH4ZAM maths library** | SH4ZAM is the fast maths library for the Dreamcast that this project uses for every square root, sine and matrix step. The helpers in this header whose names end in an underscore are for the effects' own use, not for callers; call SH4ZAM's own `shz_*` functions directly. See [the SH4ZAM rule](../methods/sh4zam-rule.md). |

## Try this first

```c
static sh4der_breath_t breath;
sh4der_breath_reset(&breath);                        /* at load, or a new placement */

/* each frame */
float b = sh4der_breath_push(&breath, sh4der_breath_raw(chest, pelvis_origin, pelvis_forward));
float g = sh4der_glint(depth, 1.0f);                 /* the flare quad's brightness */
```

Header: [include/sh4der_core.h](../../include/sh4der_core.h).

## How to add it

### Breath tracker

1. Zero a `sh4der_breath_t`, or call `sh4der_breath_reset(&b)`. Reset again on a new placement or a new map.
2. Each frame: `raw = sh4der_breath_raw(chest, pelvis_origin, pelvis_forward)` (all three in the same coordinate space; `pelvis_forward` must be a unit vector), then `breath = sh4der_breath_push(&b, raw)`.
3. Give the breath to the hologram effect's ([holo](holo.md)) `sh4der_holo_prepare`, or use it yourself.

### Glint

1. Each frame, for each flare: `sh4der_glint(depth, fade)`, with `depth` the camera depth along the view axis and `fade` a number from 0 to 1 that the brightness is multiplied by (clamped to that range). It returns 0 to `SH4DER_GLINT_BRIGHTNESS`.
2. Draw the flare as a rectangle (quad) of radius `SH4DER_GLINT_RADIUS`, scaled by `SH4DER_GLINT_SCALE_X` and `_Y`, moved `SH4DER_GLINT_OFFSET` toward the viewer.

### Colour ramp

1. Once at load: `sh4der_ramp_colours(avg, white, edge, core)`. `avg` is the texture's average colour (0 to 1 per channel); `white` (0 to 1) mixes both results toward white.

## Settings

From the header and README "Shared tuning":

| Macro | Value | Meaning |
|---|---|---|
| `SH4DER_TUBE_MAX` | 2 | Most tubes an effect's per-frame state holds |
| `SH4DER_BLOCKER_MAX` | 2 | Most blockers an effect's per-frame state holds |
| `SH4DER_BREATH_WINDOW` | 90 | How many frames the breath tracker remembers |
| `SH4DER_BREATH_SPAN` | 0.0013 | Least chest travel that counts as a full breath |
| `SH4DER_GLINT_RADIUS` | 0.025 | Flare quad radius before the scale |
| `SH4DER_GLINT_SCALE_X` | 4.0 | Horizontal scale |
| `SH4DER_GLINT_SCALE_Y` | 6.0 | Vertical scale |
| `SH4DER_GLINT_BRIGHTNESS` | 0.4 | Brightness at full |
| `SH4DER_GLINT_NEAR` | 3.0 | Full brightness within this camera depth |
| `SH4DER_GLINT_FAR` | 6.5 | No glint from this camera depth |
| `SH4DER_GLINT_OFFSET` | 0.0075 | Quad moved this far toward the viewer |
| `SH4DER_RAMP_EDGE_SAT` | 1.6 | How strongly the EDGE colour is saturated (the texture's saturation is multiplied by this) |
| `SH4DER_RAMP_CORE_SAT` | 0.25 | CORE saturation factor |

A breath tracker holds 90 floats and two counters (364 B). Nothing else here keeps any state between calls.

## Pitfalls

- **Put the library's `include` folder on the include path:** `sh4dow_dc.h` is in it.
- **An input that is not a finite number (NaN or infinity) is refused, not used.** The glint then returns 0, so the flare goes dark. A breath reading like that returns 0.5 and is not remembered.
- **A glint behind the camera is 0.**
- **A black average colour gives cyan** from `sh4der_ramp_colours`.

## See also

- [Effects index](README.md)
- [sh4dow](sh4dow.md), [blade](blade.md), [holo](holo.md)
- [The SH4ZAM rule](../methods/sh4zam-rule.md)
