---
title: "Light through thin parts [sss]: back-lit transmission, and how to add it"
tags: [effect, sss]
updated: 2026-12-06
sources: [include/sh4der_sss.h, include/sh4der_water.h, demo/ocean_scene.h, test/sss_test.c, README.md "The sss effect", 'AGENTS.md "Call order: sss (transmission)"']
---
# Light through thin parts [sss]: back-lit transmission, and how to add it

**What you will learn:** what the transmission call gives back, what it does not do, how to set up one material, how to feed it each vertex each frame, and starting values for common materials.
**For:** a programmer who wants light to glow through a thin edge that has a light behind it: an ear against a lamp, a leaf against the sun, wax, ice, or the crest of a wave.

> **In plain words.** Hold an ear up to a lamp and the edge glows red. Light gets through the thin part and comes out the other side, tinted by the material. This call works out that glow at each corner of a model and gives back a colour to add to the picture. It is a quick trick, not a real light simulation: nothing spreads through the material. It shows light only where a thin edge has the light behind it, so a surface lit from the front shows nothing. Words you may not know are in the [glossary](../glossary.md).

## Try this first

1. Make one material record at load: `sh4der_sss_init(&p, tint, absorption, gain, wrap, distortion)`. For skin, use absorption (0.5, 1.8, 3.0), wrap 0.5 and distortion 0.3. The worked example uses a gain of 0.6. The skin row's range is 0.4 to 0.8.
2. Tint: the light's own colour, so the glow takes on the light's colour.
3. Each frame, for each vertex: `sh4der_sss_rgb(&p, view, light, normal, path, coverage, entry, visibility, out)`.
4. Coverage 1 on the thin part and 0 on the thick part. Entry and visibility 1 when you have no Fresnel or shadow term.
5. Check the sign. As the light moves in front of the surface, the glow must fade to nothing. If it does not fade, the view or the light vector points the wrong way.

Header: [sh4der_sss.h](../../include/sh4der_sss.h). Starting values for other materials are below. Water: [Water waves [water]](water.md). Guide: [Surfaces and materials](../start-here/genre-surfaces-and-materials.md).

## What it does

It gives back a colour for each vertex: the light that comes through a thin or translucent part of a surface, toward the eye, tinted by the material. You add that colour to the picture.

    out = tint x exp(-absorption x path) x entry x coverage x back x visibility x gain

    back = saturate((wrap - (view . light + distortion x view . normal)) / (1 + wrap))

- **tint** is the light's colour as it enters. **absorption** is the loss per unit of path, per channel. The channel absorbed least is the colour the material glows.
- **path** is your thickness, in units of 1 / absorption. A path of 1 lets through exp(-absorption) of a channel.
- **back** is how directly the light sits behind the surface, as seen from the eye. With wrap 0 and distortion 0 it is full when the light is straight behind, and 0 from side-on to front-lit.
- **wrap** lights the side-on part too. 0.3 to 1 suits skin and leaves.
- **distortion** bends the through direction along the normal. 0.1 to 0.5 suits curved thin shapes.
- **coverage, entry, visibility** are each 0 to 1: how much of the surface is thin, how much light gets in (1 minus a Fresnel term, say), and whether the light reaches the surface (a shadow term). Visibility 0 gives exactly 0.
- **gain** is the overall strength.

**What it is not.** It is not a multiple-scattering solve. There is no diffusion profile and no blur across the surface, and nothing conserves energy beyond the weights you give it. It draws nothing itself.

**Water.** `sh4der_water_crest_sss` wraps this call for a wave crest. The crest value, 0 to 1, is the coverage, and the path runs from the thick length (crest 0) to the thin length (crest 1).

## When to use it

- Thin edges with a light behind them: ears and fingers, leaves, curtains, paper lanterns, wax, ice, a wave's crest against a low sun.
- Not for thick opaque bodies, front-lit scenes, or flat-shaded low-polygon models where one colour covers a big face. For those, use [corner darkening [ao]](ao.md) or a glow.

## How to add it

What you need: SH4ZAM linked, `include/` on the include path, a thickness for each vertex (step 2 below), and a unit light direction each frame.

### At load

1. For each material, `sh4der_sss_init(&p, tint, absorption, gain, wrap, distortion)`. Each record is 40 bytes.
2. Bake a thickness for each vertex. For each vertex, shoot a ray inward along the negative normal and take the distance to the first hit on the model's own triangles. Cap it, so a vertex that hits nothing counts as thick. Store one value a vertex. In Blender, an Ambient Occlusion node with Inside on and the distance set to your cap, baked to a vertex colour, gives the same thing.
3. Paint a thin mask: one byte a vertex, 255 where the material is thin enough to glow (an ear's rim, a leaf's blade, an orange's flesh), and 0 where it is solid (a rind, a torso, a metal fitting).

### Each frame

4. Take the light direction, unit, from the surface to the light. For a moving light, recompute it each frame. The thickness and the mask stay as they are.
5. For each vertex: `view` is the unit direction from the surface to the eye, and `normal` is the unit normal. The normal is read only when distortion is not 0.
6. Call `sh4der_sss_rgb`. Clamp each channel to 0..1 when you pack it, because the gain can take a channel above 1. Put the result in the PVR offset colour (set `gen.specular = 1` on the textured header, so the offset colour is added after the texture and the glow shows on a dark texture too), or add it to the vertex colour.

### Static light

A light that stands still can be fixed at build time. A light that moves changes only this call's input. A visibility term made from a shadow map, though, has to be made again with each new map, and on route B of the [sun shadow map [psm]](psm.md) the static casters' map is drawn again with each step of a moving light. See [static lights](../methods/static-lights.md).

### Code sketch

The skin row: the material is set up at load, and each vertex is one call per frame.

```c
#include "sh4der_sss.h"

static sh4der_sss_t skin;

void skin_init(void) {                      /* at load */
    static const float tint[3]   = { 1.0f, 0.95f, 0.85f };   /* the light's own colour */
    static const float absorb[3] = { 0.5f, 1.8f, 3.0f };     /* the skin row */
    sh4der_sss_init(&skin, tint, absorb, 0.6f, 0.5f, 0.3f);  /* gain, wrap, distortion */
}

/* Per vertex, per frame. p, n: world position and unit normal. eye: world position.
   light: unit, from the surface to the light. path: the baked thickness, in the material's
   unit. mask: the thin mask, 0 .. 255. Returns ARGB for the offset colour. */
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

A different material is a different record. Pick the record per vertex group. The line that changes the material is `sh4der_sss_init`.

### Starting values per material

These are starting values set by hand, to tune by eye. They are not from reference data. Each is a tint of the light's own colour, with a path near 1 to begin with.

| Material | absorption (r, g, b) | wrap | distortion | Notes |
|---|---|---|---|---|
| Skin (ear, fingers, cheeks) | 0.5, 1.8, 3.0 | 0.5 | 0.3 | Path from a thickness bake; gain 0.4 to 0.8. |
| Leaf, thin foliage | 1.2, 0.3, 1.8 | 0.8 | 0.2 | Coverage 1 on the blade, a short constant path. |
| Grape, lime, green fruit | 1.5, 0.4, 1.2 | 0.4 | 0.3 | Thickness bake; the rind stays opaque (coverage 0). |
| Orange, citrus slice, gummy | 0.3, 1.2, 3.0 | 0.3 | 0.4 | Slices are thin: a short path glows bright. |
| Honey, amber, jelly | 0.4, 1.0, 3.5 | 0.2 | 0.4 | Deeper colour as the path grows. |
| Milk, cheese, wax, candle | 0.3, 0.4, 0.9 | 0.6 | 0.2 | Strong scatterers: high wrap, soft glow. |
| Marble, alabaster | 0.5, 0.6, 0.8 | 0.7 | 0.1 | Near-neutral; a faint warm edge. |
| Jade | 1.4, 0.4, 0.9 | 0.5 | 0.2 | Green glow, thick path. |
| Ice, glacial snow | 1.0, 0.25, 0.15 | 0.3 | 0.3 | Blue at depth. |
| Cloth, paper, lantern | 0.2, 0.3, 0.5 | 0.4 | 0.1 | Coverage 1, a small constant path, the lamp behind. |
| Water crest | 0.50, 0.13, 0.07 | 0 | 0 | The sunset sea demo (`demo/ocean_scene.h`): tint (1.0, 0.58, 0.30), gain 0.25, the crest wrapper with a thin path of 0.4 and a thick path of 4.4. |

**Worked guidance.**

- **Orange slice or gummy.** Use the orange row. The mask is the flesh, and the rind is 0 so it stays opaque. A short path makes the slice glow bright. A thicker wedge glows deeper and redder.
- **Grape or lime.** Use the grape row. Distortion bends the light along the curved skin, and the skin ring is 0 in the mask.
- **Candle or cheese.** Use the wax row. A small absorption and a high wrap give a soft glow over the whole body. For a candle, the flame's direction is the light.
- **Leaf.** Coverage 255 on the blade, a short constant path, and the sun behind the canopy.
- **A moving light.** Recompute the light each frame. The glow follows with no rebake, because only the thickness and the mask are fixed.

**Where it looks best.**

- Characters: an ear against the sun, fingers over a flame, a cheek and a nose wing in a rim light. Wrap 0.3 to 1, with a thickness bake.
- Food and props: a held grape, a lime wedge, an orange slice, jelly, honey, a candle, a glass of milk, with a short path and a warm lamp behind.
- Stone and ice: a marble bust against a window, jade, alabaster, a block of ice in a low sun. High wrap and a thick path.
- Foliage and cloth: leaves against the sky, curtains, banners, sails, paper lanterns. Coverage 1 and a constant path.
- Water: wave crests against a low sun, with the crest height as the coverage.

## Settings that matter

There is no macro table for this effect. These are the call's arguments, and the material's settings are the `sh4der_sss_init` line.

| Argument | Set by | What it does | Range |
|---|---|---|---|
| tint | `sh4der_sss_init` | The light's colour as it enters. Usually the light's own colour. | RGB, 0 to 1 |
| absorption | `sh4der_sss_init` | Loss per unit path, per channel. The channel absorbed least is the colour that glows. | 0 or more |
| gain | `sh4der_sss_init` | Overall strength. | any |
| wrap | `sh4der_sss_init` | 0: only light straight behind counts. 0.3 to 1: side-on light counts too. | 0 or more |
| distortion | `sh4der_sss_init` | 0: light straight through. 0.1 to 0.5: bends along the normal on curved thin shapes. | any |
| path | per vertex | Thickness, in units of 1 / absorption. A negative path counts as 0. | any |
| coverage | per vertex | How much of the vertex is thin enough to pass light. | 0 to 1 |
| entry | per vertex | Light that gets in at all: 1 minus a Fresnel term, or 1 with none. | 0 to 1 |
| visibility | per vertex | Whether light reaches the surface: a shadow term, or 1 with none. 0 gives exactly 0. | 0 to 1 |

Memory: 40 bytes a material, and nothing in video memory.

## Pitfalls

- **The glow never fades as the light moves in front.** A sign is wrong. `view` runs from the surface to the eye, and `light` from the surface to the light. A light vector that points from the light to the surface has the wrong sign.
- **No glow at all.** The path is too large for the absorption. Try a smaller path.
- **Light through a shadowed surface.** Without a visibility term the light shines through what it cannot reach. Pass a shadow term, such as the sun visibility in [soft character shadows [sh4dow]](sh4dow.md). With no shadow term at all, pass 1, and accept that a shadowed surface will glow.
- **The glow smears across a face.** The result is per vertex and the PVR interpolates it across each triangle. A thin part on three large triangles smears. Give the thin part more vertices, or bake the thickness there.
- **Thick, opaque or front-lit parts.** The effect shows nothing there by design. Use [corner darkening [ao]](ao.md) or a glow for them.
- **Clamp when you pack.** The result is not clamped, and the gain can take a channel above 1.
- **Distortion 0 means the normal is not read.** You may pass any normal then.
- **Water crest paths run the other way.** The crest wrapper's path runs from the thick length (crest 0) to the thin length (crest 1).

## Related

- [Water waves [water]](water.md): the crest wrapper and the wave maths it uses.
- [Corner darkening [ao]](ao.md): the other per-vertex light, for flat or thick parts.
- [Soft character shadows [sh4dow]](sh4dow.md): the library's soft shadows, a source for a visibility term.
- [Static lights](../methods/static-lights.md): why a fixed light keeps shadow terms cheap.
- [Surfaces and materials](../start-here/genre-surfaces-and-materials.md): the genre guide.
