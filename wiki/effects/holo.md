---
title: "Hologram Inner Light"
tags: [effect, holo]
updated: 2026-12-06
sources: [include/sh4der_holo.h, src/sh4der_holo.c, include/sh4der_core.h (the breath tracker, the glint), src/sh4der_core.c (the glint's code), wiki/reference.md "The holo effect"]
---
# Hologram Inner Light

**What you will learn:** how to light a see-through body from inside with a glowing core that breathes with the body's own pose, and how to add the small glint flare at the chest.

**For:** a programmer drawing a hologram, a ghost, a jellyfish or any translucent body with a light inside it.

> **In plain words.** Put a soft light inside a see-through body, like a hologram's chest. The light is brightest at its centre and fades out toward the edges, so the body looks lit from within. The light grows as the body breathes in and dims as it breathes out. The breathing comes from the skeleton's own pose, so the glow moves with the animation and needs no clock of its own. A small bright flare, the glint, can sit at the chest and show when the camera is close.

## What it looks like

A translucent body (a hologram, a ghost, a glass shell) with a soft round glow at one point inside it, the chest. The glow is strongest in the middle and fades out to nothing at a set distance. When the body breathes in, the glow gets stronger and the body gets a little brighter. When it breathes out, the glow settles to a lower level but never goes out. The body's surface colour comes from its own texture, lit by a colour that the glow adds on top.

## How to add it

The effect gives each vertex a colour. Each frame the library fills a table of 64 colours, and then each vertex only looks up one entry in that table, which is cheap.

1. **Start the settings.** Declare `sh4der_holo_params_t p;` and call `sh4der_holo_params_default(&p);`. It fills every field with the `SH4DER_HOLO_*` values in the settings table below. Call `sh4der_holo_params_valid(&p)` if you change any field: it returns 1 when the values are usable.

2. **Give each vertex a weight, once, at load.** Call `sh4der_holo_weights(&p, xyz, xyz_stride, weight, count)`, where `xyz` is the body's bind-pose positions (x, y, z floats; the bind pose is the pose the body has before any animation moves it), `xyz_stride` is the distance in bytes from one vertex to the next, and `weight` is a `uint8_t` array of `count` entries. Each weight is 0 to 63: how close the vertex is to the core. Bad parameters give weight 0 everywhere.

3. **Keep one breath tracker per instance.** The breath tracker is a small record that remembers the recent chest movement, so it can tell breathing in from breathing out. Declare `sh4der_breath_t breath;` and call `sh4der_breath_reset(&breath);` before the first frame (or zero it).

4. **Each frame, feed the breath.** Read the chest's position from the pose, and the pelvis's position and facing direction too. `pelvis_origin` is the pelvis's position, and `pelvis_forward` is the direction the pelvis faces (a unit vector). The raw value is how far the chest sits along that facing direction, measured from the pelvis: `(chest - pelvis origin) . pelvis forward`. Call `float raw = sh4der_breath_raw(chest, pelvis_origin, pelvis_forward);`, then `float b = sh4der_breath_push(&breath, raw);`. `b` is 0 (breath out) to 1 (breath in). Use one space for every raw value, either world space or model space. A raw value that is not a number is not remembered and gives 0.5.

5. **Each frame, fill the table.** Call `sh4der_holo_prepare(&frame, &p, b, fade);` where `fade` is 0 to 1 and becomes the alpha of every colour. The call returns 0 on bad parameters and leaves a cleared table (every entry 0).

6. **Each vertex, get its colour.** Either call `uint32_t c = sh4der_holo_argb(&frame, weight[i]);` in your own loop, or call `sh4der_holo_shade(&frame, weight, out, out_stride, count);` for a whole array (`out_stride` in bytes).

7. **Draw the body alpha-blended,** with the texture multiplied by that colour (the vertex colour is the glow).

8. **Optional: the glint.** The glint is declared in the shared core header, `sh4der_core.h`, and its code is in `src/sh4der_core.c`. The call `sh4der_glint(depth, fade)` returns the flare's brightness. Here `depth` is the distance from the camera along its view direction (straight ahead of the camera). Its brightness is 0 at a camera depth of `SH4DER_GLINT_FAR` (6.5) and full at `SH4DER_GLINT_NEAR` (3.0) or nearer, so it grows as the camera gets closer. Full brightness is `SH4DER_GLINT_BRIGHTNESS`, and the result is then multiplied by `fade`. Behind the camera it gives 0. Draw a soft quad (a flat shape with four corners) at the chest, added to what is behind it so that it brightens it, with a half size of `SH4DER_GLINT_RADIUS` times `SH4DER_GLINT_SCALE_X` across and `SH4DER_GLINT_RADIUS` times `SH4DER_GLINT_SCALE_Y` up. Move the quad `SH4DER_GLINT_OFFSET` toward the viewer, keep the depth test, and turn the depth write off.

## Settings

Default values are the header's macros (`include/sh4der_holo.h`, lines 62 to 77, and `include/sh4der_core.h`, lines 88 to 102).

| Macro | Default | What it does |
|---|---|---|
| `SH4DER_HOLO_LEVELS` | 64 | Weight steps: the table's entries. Fixed. |
| `SH4DER_HOLO_GLOW_BASE` | 0.90 | Body brightness factor at breath out. |
| `SH4DER_HOLO_GLOW_AMP` | 0.10 | Added to the body factor at breath in. |
| `SH4DER_HOLO_BASE` | 0.60 | Core strength at breath out. It never goes out. |
| `SH4DER_HOLO_AMP` | 0.40 | Added to the core strength at breath in. |
| `SH4DER_HOLO_BODY` | 0.62 | How bright each vertex is away from the core. Bake the body texture 1 / 0.62 times brighter, so the body shows its texture as painted. |
| `SH4DER_HOLO_ADD` | 0.40 | Level the core adds at its centre. |
| `SH4DER_HOLO_X` | -0.00642 | Core centre x, in the bind model's units. |
| `SH4DER_HOLO_Y` | 0.0 | Core centre y. |
| `SH4DER_HOLO_Z` | 0.13477 | Core centre z. |
| `SH4DER_HOLO_INNER` | 0.010 | Full core within this distance of the centre. |
| `SH4DER_HOLO_OUTER` | 0.055 | No core from this distance. Must be larger than `INNER`. |
| `SH4DER_BREATH_WINDOW` | 90 | Frames the breath tracker remembers (`sh4der_core.h`). |
| `SH4DER_BREATH_SPAN` | 0.0013 | Least chest travel that counts as a full breath. |
| `SH4DER_GLINT_RADIUS` | 0.025 | Glint quad radius before the scale. |
| `SH4DER_GLINT_SCALE_X` | 4.0 | Glint horizontal scale. |
| `SH4DER_GLINT_SCALE_Y` | 6.0 | Glint vertical scale. |
| `SH4DER_GLINT_BRIGHTNESS` | 0.4 | Glint brightness at full. |
| `SH4DER_GLINT_NEAR` | 3.0 | Glint at full brightness within this camera depth. |
| `SH4DER_GLINT_FAR` | 6.5 | No glint from this camera depth. |
| `SH4DER_GLINT_OFFSET` | 0.0075 | How far the glint quad moves toward the viewer. |

The core's size and centre are in the bind model's units. For another body, put the core on its chest in the bind pose and adjust `X`, `Y`, `Z`, `INNER` and `OUTER` until it sits there.

## Pitfalls

- **Bake the texture brighter.** The body's vertex level is `SH4DER_HOLO_BODY`. Bake the texture at 1 / body (about 1.6 times) so the colour table can bring it back down to the painted look.
- **Weights come from the bind pose.** Take the weights once, at load, from the positions the body has before it is posed. Weights made from a moving pose make the core slide over the body.
- **Bad parameters clear the table.** `sh4der_holo_prepare` returns 0 and sets every entry to 0, so the body draws with no glow rather than a wrong one. Check its return value while you tune.
- **Breath values.** A breath that is not a number counts as 0.5. A raw value that is not a number is not remembered by the tracker.
- **The glint's depth.** Move the glint quad toward the viewer and keep the depth test, or it shows through the body. Turn the depth write off, or the glint hides what is drawn after it.
- **The alpha is the fade.** The table's alpha is the `fade` you pass, so set it to 0 to hide the body and the glow together.

## Related

- [Shared parts](core.md): the breath tracker, the glint and the ramp that all the effects share.
- [Glossary](../glossary.md)
- [Shadows on a character](sh4dow.md): the soft shadow of a posed body, in the same skeleton-first order.
