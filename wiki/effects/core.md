---
title: "Shared parts (core)"
tags: [effect, core]
updated: 2026-12-06
sources: [include/sh4der_core.h, src/sh4der_core.c, README.md "The core (shared parts)", README.md "Shared tuning"]
---
# Shared parts (core)

**What you will learn:** what the shared parts are (most effects include `sh4der_core.h`), and how to call them yourself.
**For:** a programmer using any effect, or building a new effect from the shared pieces.

## What it is

The shared toolbox the other effects use. Nothing here is drawn on its own; it is maths only and never talks to the PVR. Use it when you write your own effect, so you do not write these pieces again.

## The parts

| Part | What it does |
|---|---|
| **Feather** | The soft column edge from [sh4dow](sh4dow.md), used by every effect that fades at an edge. |
| **Tube and blocker** (`sh4der_tube_t`, `sh4der_blocker_t`) | The shapes of light bands and the soft balls that slide along them, for [blade](blade.md). |
| **Breath tracker** (`sh4der_breath_t`) | Turns a body's chest movement into a number from 0 (breathing out) to 1 (breathing in), for [holo](holo.md). |
| **Glint** (`sh4der_glint`) | How bright a small flare on a light is, by its depth from the camera: full when close, gone when far. |
| **Colour ramp** (`sh4der_ramp_colours`) | An EDGE and a CORE colour from a texture's average colour. |
| **SH4ZAM steps** | Internal to the effects. The helpers whose names end in an underscore are not for callers; call SH4ZAM's own `shz_*` functions directly. See [the SH4ZAM rule](../methods/sh4zam-rule.md). |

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
2. Each frame: `raw = sh4der_breath_raw(chest, pelvis_origin, pelvis_forward)` (all three in one space; `pelvis_forward` a unit vector), then `breath = sh4der_breath_push(&b, raw)`.
3. Give the breath to [holo](holo.md)'s `sh4der_holo_prepare`, or use it yourself.

### Glint

1. Each frame, for each flare: `sh4der_glint(depth, fade)`, with `depth` the camera depth along the view axis and `fade` 0 to 1. It returns 0 to `SH4DER_GLINT_BRIGHTNESS`.
2. Draw the flare quad `SH4DER_GLINT_RADIUS` scaled by `SH4DER_GLINT_SCALE_X` and `_Y`, moved `SH4DER_GLINT_OFFSET` toward the viewer.

### Colour ramp

1. Once at load: `sh4der_ramp_colours(avg, white, edge, core)`. `avg` is the texture's average colour (0 to 1 a channel); `white` (0 to 1) mixes both results toward white.

## Settings

From the header and README "Shared tuning":

| Macro | Value | Meaning |
|---|---|---|
| `SH4DER_TUBE_MAX` | 2 | Tubes an effect frame holds |
| `SH4DER_BLOCKER_MAX` | 2 | Blockers an effect frame holds |
| `SH4DER_BREATH_WINDOW` | 90 | Frames the breath tracker remembers (90 frames) |
| `SH4DER_BREATH_SPAN` | 0.0013 | Least chest travel that counts as a full breath |
| `SH4DER_GLINT_RADIUS` | 0.025 | Flare quad radius before the scale |
| `SH4DER_GLINT_SCALE_X` | 4.0 | Horizontal scale |
| `SH4DER_GLINT_SCALE_Y` | 6.0 | Vertical scale |
| `SH4DER_GLINT_BRIGHTNESS` | 0.4 | Brightness at full |
| `SH4DER_GLINT_NEAR` | 3.0 | Full brightness within this camera depth |
| `SH4DER_GLINT_FAR` | 6.5 | No glint from this camera depth |
| `SH4DER_GLINT_OFFSET` | 0.0075 | Quad moved this far toward the viewer |
| `SH4DER_RAMP_EDGE_SAT` | 1.6 | EDGE saturation factor |
| `SH4DER_RAMP_CORE_SAT` | 0.25 | CORE saturation factor |

A breath tracker holds 90 floats and two counters (364 B); everything else keeps no state.

## Pitfalls

- **Put the library's `include` folder on the include path:** `sh4dow_dc.h` is in it.
- **A non-finite input is refused, not used.** A glint reads 0 (the flare goes dark). A non-finite breath reads 0.5 and is not remembered.
- **A glint behind the camera is 0.**
- **A black average colour gives cyan** from `sh4der_ramp_colours`.

## See also

- [Effects index](README.md)
- [sh4dow](sh4dow.md), [blade](blade.md), [holo](holo.md)
- [The SH4ZAM rule](../methods/sh4zam-rule.md)
