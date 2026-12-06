---
title: "Light through thin parts [sss]: back-lit transmission, and how to add it"
tags: [effect, sss]
updated: 2026-12-06
sources: [include/sh4der_sss.h, include/sh4der_water.h, demo/ocean_scene.h, test/sss_test.c, README.md "The sss effect", 'AGENTS.md "Call order: sss (transmission)"']
---
# Light through thin parts [sss]: back-lit transmission, and how to add it

**What you will learn:** what the transmission call gives back, what it does not do, how to set up one material, how to pass it each vertex every frame, and starting values for common materials.
**For:** a programmer who wants light to glow through a thin edge that has a light behind it: an ear against a lamp, a leaf against the sun, wax, ice, or the crest of a wave.

> **In plain words.** Hold an ear up to a lamp and the edge glows red. Light gets through the thin part and comes out the other side, tinted by the material. This call works out that glow at each vertex (each corner) of a model, and gives back a colour to add to the picture. It is a quick trick, not a real light simulation: nothing spreads through the material. It shows light only where a thin edge has the light behind it, so a surface lit from the front shows nothing. Words you may not know are in the [glossary](../glossary.md).

## Try this first

1. At load, make one material record with `sh4der_sss_init(&p, tint, absorption, gain, wrap, distortion)`. For skin, use absorption (0.5, 1.8, 3.0), wrap 0.5 and distortion 0.3. The worked example uses a gain of 0.6. The skin row in the table below suggests a gain from 0.4 to 0.8.
2. For the tint, use the light's own colour. The glow then takes on the colour of the light.
3. Each frame, for each vertex, call `sh4der_sss_rgb(&p, view, light, normal, path, coverage, entry, visibility, out)`.
4. Give coverage 1 on the thin part and 0 on the thick part. Give entry and visibility 1 when you have no Fresnel term (how much a surface reflects, which depends on the angle you look at it from) and no shadow term.
5. Check the signs. As the light moves in front of the surface, the glow must fade to nothing. If it does not, the view or the light direction points the wrong way.

Header: [sh4der_sss.h](../../include/sh4der_sss.h). Starting values for other materials are in the table further down. Water: [Water waves [water]](water.md). Guide: [Surfaces and materials](../start-here/genre-surfaces-and-materials.md).

## What it does

For each vertex, the call gives back a colour: the light that passes through a thin or see-through part of a surface and travels toward the eye, tinted by the material. You add that colour to the picture.

    out = tint x exp(-absorption x path) x entry x coverage x back x visibility x gain

    back = saturate((wrap - (view . light + distortion x view . normal)) / (1 + wrap))

In these lines, `a . b` is the dot product of two directions, and `saturate` clamps a number to the range 0 to 1.

- **tint** is the light's colour as it goes in. **absorption** is how much of each colour channel (red, green and blue) is lost per unit of path. The channel absorbed least is the colour the material glows.
- **path** is the thickness of the material at that vertex, in units of 1 / absorption. A path of 1 lets through exp(-absorption) of a channel.
- **back** measures how directly the light sits behind the surface, as seen from the eye. With wrap 0 and distortion 0, it is full when the light is straight behind the surface, and 0 from side-on to front-lit.
- **wrap** also lights the parts that are side-on to the light. Values from 0.3 to 1 suit skin and leaves.
- **distortion** bends the direction the light travels through, along the surface normal (the line that sticks out of the surface). Values from 0.1 to 0.5 suit curved thin shapes.
- **coverage**, **entry** and **visibility** each run from 0 to 1. Coverage is how much of the surface is thin enough to pass light. Entry is how much light gets in at all (1 minus a Fresnel term, for example). Visibility is whether the light reaches the surface at all (a shadow term). A visibility of 0 gives exactly 0.
- **gain** is the overall strength.

**What it is not.** It is not a multiple-scattering solve, which would follow light bouncing many times inside the material. It has no diffusion profile, and no blur across the surface. Nothing keeps the light in balance beyond the weights you give it. It draws nothing itself.

**Water.** `sh4der_water_crest_sss` wraps this call for a wave crest. The crest value, from 0 to 1, is used as the coverage. The path runs from the thick length (at crest 0) to the thin length (at crest 1).

## When to use it

- Thin edges with a light behind them: ears and fingers, leaves, curtains, paper lanterns, wax, ice, and a wave's crest against a low sun.
- Not for thick opaque bodies, for scenes lit from the front, or for flat-shaded low-polygon models where one colour covers a big face. For those, use [corner darkening [ao]](ao.md) or a glow.

## How to add it

What you need: SH4ZAM linked, `include/` on your include path, a thickness for each vertex (step 2 below), and a light direction of unit length each frame.

### At load

1. For each material, call `sh4der_sss_init(&p, tint, absorption, gain, wrap, distortion)`. Each record takes 40 bytes.
2. Bake a thickness for each vertex. For each vertex, shoot a ray inward, along the negative normal, and measure the distance to the first hit on the model's own triangles. Set a cap on that distance, so that a vertex whose ray hits nothing counts as thick. Store one value for each vertex. In Blender, an Ambient Occlusion node with Inside turned on and the distance set to your cap, baked to a vertex colour, gives the same thing.
3. Paint a thin mask: one byte for each vertex. Use 255 where the material is thin enough to glow (an ear's rim, a leaf's blade, an orange's flesh), and 0 where it is solid (a rind, a torso, a metal fitting).

### Each frame

4. Work out the light direction: a unit vector (length 1) from the surface to the light. For a moving light, recalculate it every frame. The thickness and the mask stay as they are.
5. For each vertex, work out `view`, the unit direction from the surface to the eye, and take `normal`, the unit normal. The normal is read only when distortion is not 0.
6. Call `sh4der_sss_rgb`. When you pack the colour, clamp each channel to the range 0 to 1, because the gain can push a channel above 1. Put the result in the PVR's offset colour: a second colour that the PVR (the Dreamcast's graphics chip) adds after the texture. To use it, set `gen.specular = 1` on the textured header. The glow then shows even on a dark texture. You can also add the result to the vertex colour instead.

### Static light

A light that stands still can be fixed at build time. A light that moves changes only this call's inputs. A visibility term made from a shadow map is different: it must be made again whenever the map changes. When the main processor draws the shadow map in RAM and does the shadow check itself, so a thing can shadow itself (route B of the [sun shadow map [psm]](psm.md)), the map of the static casters (the objects that cast shadows and do not move) is drawn again at each step of a moving light. See [static lights](../methods/static-lights.md).

### Code sketch

The skin row: the material is set up at load, and each vertex takes one call per frame.

```c
#include "sh4der_sss.h"

static sh4der_sss_t skin;

void skin_init(void) {                      /* at load */
    static const float tint[3]   = { 1.0f, 0.95f, 0.85f };   /* the light's own colour */
    static const float absorb[3] = { 0.5f, 1.8f, 3.0f };     /* the skin row */
    sh4der_sss_init(&skin, tint, absorb, 0.6f, 0.5f, 0.3f);  /* gain, wrap, distortion */
}

/* Once per vertex, each frame. p: the vertex's world position. n: its unit normal.
   eye: the eye's world position. light: a unit vector from the surface to the light.
   path: the baked thickness, in the material's units. mask: the thin mask, from 0 to 255.
   Returns the ARGB offset colour. */
uint32_t skin_offset(const float p[3], const float n[3], const float eye[3], const float light[3],
                     float path, uint8_t mask) {
    float view[3] = { eye[0] - p[0], eye[1] - p[1], eye[2] - p[2] }, rgb[3];
    uint32_t out = 0xFF000000u;
    int k;

    sh4der_norm3_(view);                    /* unit, from the surface to the eye */
    sh4der_sss_rgb(&skin, view, light, n, path, mask * (1.0f / 255.0f), 1.0f, 1.0f, rgb);
    for (k = 0; k < 3; k++)
        out |= (uint32_t)(sh4der_sat_(rgb[k]) * 255.0f + 0.5f) << (16 - 8 * k);
    return out;
}
```

A different material needs a different record. Choose the record for each group of vertices. The line that sets the material is the `sh4der_sss_init` call.

### Starting values per material

These are starting values picked by hand, to be tuned by eye. They are not taken from reference data. Each row uses a tint of the light's own colour, and a path near 1 to start with.

| Material | absorption (r, g, b) | wrap | distortion | Notes |
|---|---|---|---|---|
| Skin (ear, fingers, cheeks) | 0.5, 1.8, 3.0 | 0.5 | 0.3 | Take the path from a thickness bake. Gain from 0.4 to 0.8. |
| Leaf, thin foliage | 1.2, 0.3, 1.8 | 0.8 | 0.2 | Coverage 1 on the blade, and a short constant path. |
| Grape, lime, green fruit | 1.5, 0.4, 1.2 | 0.4 | 0.3 | Use a thickness bake. The rind stays opaque (coverage 0). |
| Orange, citrus slice, gummy | 0.3, 1.2, 3.0 | 0.3 | 0.4 | Slices are thin, so a short path glows bright. |
| Honey, amber, jelly | 0.4, 1.0, 3.5 | 0.2 | 0.4 | The colour gets deeper as the path grows. |
| Milk, cheese, wax, candle | 0.3, 0.4, 0.9 | 0.6 | 0.2 | Strong scatterers: high wrap, and a soft glow. |
| Marble, alabaster | 0.5, 0.6, 0.8 | 0.7 | 0.1 | Close to neutral, with a faint warm edge. |
| Jade | 1.4, 0.4, 0.9 | 0.5 | 0.2 | Green glow, with a thick path. |
| Ice, glacial snow | 1.0, 0.25, 0.15 | 0.3 | 0.3 | Blue at depth. |
| Cloth, paper, lantern | 0.2, 0.3, 0.5 | 0.4 | 0.1 | Coverage 1, a small constant path, and the lamp behind. |
| Water crest | 0.50, 0.13, 0.07 | 0 | 0 | The sunset sea demo (`demo/ocean_scene.h`): tint (1.0, 0.58, 0.30), gain 0.25, and the crest wrapper with a thin path of 0.4 and a thick path of 4.4. |

**Worked guidance.**

- **Orange slice or gummy.** Use the orange row. The mask covers the flesh, and the rind gets 0 so that it stays opaque. A short path makes the slice glow bright. A thicker wedge glows deeper and redder.
- **Grape or lime.** Use the grape row. Distortion bends the light along the curved skin, and the skin ring gets 0 in the mask.
- **Candle or cheese.** Use the wax row. A small absorption and a high wrap give a soft glow over the whole body. For a candle, use the flame's direction as the light.
- **Leaf.** Mask 255 on the blade (coverage 1, see step 3), a short constant path, and the sun behind the canopy.
- **A moving light.** Recalculate the light each frame. The glow follows it with no rebake, because only the thickness and the mask are fixed in advance.

**Where it looks best.**

- **Characters:** an ear against the sun, fingers over a flame, a cheek and a nose wing in a rim light. Use a wrap of 0.3 to 1, with a thickness bake.
- **Food and props:** a held grape, a lime wedge, an orange slice, jelly, honey, a candle, a glass of milk, with a short path and a warm lamp behind.
- **Stone and ice:** a marble bust against a window, jade, alabaster, a block of ice in a low sun. High wrap and a thick path.
- **Foliage and cloth:** leaves against the sky, curtains, banners, sails, paper lanterns. Coverage 1 and a constant path.
- **Water:** wave crests against a low sun, with the crest height as the coverage.

## Settings that matter

This effect has no table of macros. The table below lists the call's arguments. A material's settings are the arguments of its `sh4der_sss_init` line.

| Argument | Set by | What it does | Range |
|---|---|---|---|
| tint | `sh4der_sss_init` | The light's colour as it goes in. Usually the light's own colour. | RGB, 0 to 1 |
| absorption | `sh4der_sss_init` | How much of each channel is lost per unit of path. The channel absorbed least is the colour that glows. | 0 or more |
| gain | `sh4der_sss_init` | The overall strength. | any |
| wrap | `sh4der_sss_init` | 0: only light straight behind counts. 0.3 to 1: side-on light counts too. | 0 or more |
| distortion | `sh4der_sss_init` | 0: light goes straight through. 0.1 to 0.5: bends along the normal on curved thin shapes. | any |
| path | per vertex | The thickness, in units of 1 / absorption. A negative path counts as 0. | any |
| coverage | per vertex | How much of the vertex is thin enough to pass light. | 0 to 1 |
| entry | per vertex | How much light gets in at all: 1 minus a Fresnel term, or 1 with none. | 0 to 1 |
| visibility | per vertex | Whether light reaches the surface: a shadow term, or 1 with none. 0 gives exactly 0. | 0 to 1 |

Memory: 40 bytes for each material, and nothing in video memory.

## Pitfalls

- **The glow never fades as the light moves in front.** A sign is wrong. `view` must run from the surface to the eye, and `light` from the surface to the light. A light vector that points from the light to the surface has the wrong sign.
- **No glow at all.** The path is too large for the absorption. Try a smaller path.
- **Light shining through shadow.** Without a visibility term, the light shines through places it cannot reach. Pass a shadow term, such as the sun visibility in [soft character shadows [sh4dow]](sh4dow.md). With no shadow term at all, pass 1, and accept that a shadowed surface will glow.
- **The glow smears across a face.** The result is worked out per vertex, and the PVR (the graphics chip) spreads it across each triangle. A thin part on three large triangles smears. Give the thin part more vertices, or bake the thickness there.
- **Thick, opaque or front-lit parts.** The effect shows nothing there, by design. Use [corner darkening [ao]](ao.md) or a glow for them.
- **Clamp when you pack.** The result is not clamped, and the gain can push a channel above 1.
- **With distortion 0, the normal is not read.** You may pass any normal then.
- **Water crest paths run from thick to thin.** In the crest wrapper the path is the thick length at crest 0 and the thin length at crest 1. So the higher the crest, the shorter the path the light takes through the water, and the more it glows. If you pass the two lengths the other way round, the crests get the long path and stay dim.

## Related

- [Water waves [water]](water.md): the crest wrapper, and the wave maths it uses.
- [Corner darkening [ao]](ao.md): the other per-vertex light, for flat or thick parts.
- [Soft character shadows [sh4dow]](sh4dow.md): the library's soft shadows for characters, a source of a visibility term.
- [Static lights](../methods/static-lights.md): why a fixed light keeps shadow terms cheap.
- [Surfaces and materials](../start-here/genre-surfaces-and-materials.md): a guide to effects like this one.
