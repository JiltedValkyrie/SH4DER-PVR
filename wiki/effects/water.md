---
title: "Water waves [water]: waves, reflection and glow for a sea or lake, and how to add them"
tags: [effect, water]
updated: 2026-12-06
sources: [include/sh4der_water.h, include/sh4der_sss.h, README.md "The water effect", demo/ocean.c, demo/ocean_scene.h]
---
# Water waves [water]: waves, reflection and glow for a sea or lake, and how to add them

**What you will learn:** how to give a sea or lake mesh its moving waves, its reflection of the sky, and the glow where a wave top is lit from behind, one vertex at a time, and what each call returns.
**For:** a programmer drawing a sea, a lake or a puddle as a mesh of vertices.

> **In plain words.** A sea or lake is drawn as a grid of points (vertices). For each point, this code works out how high the water is, which way it tilts, where the sky is mirrored in it, how much light bounces off rather than going in, and how much light shines through a wave top. The waves are a sum of a few long swells and some short ripples. The viewer sees water that rolls, reflects the sky, and glows where a crest is lit from behind. The [glossary](../glossary.md) explains the chip terms.

## Try this first

1. Build a wave table of `sh4der_water_wave_t` entries, 28 bytes each. The ocean demo uses seven: four long swells (`ripple` 0) and three short ripples (`ripple` 1). Its first row is `{ 0.28, 0.96, 0.130, 15.0, 4.84, 0.2, 0 }`: direction x, direction z, amplitude, wavelength, speed, phase, ripple.
2. Keep every wave valid: a wavelength above 0, and a direction of unit length. A wave with a wavelength of 0, below 0 or not finite is skipped. The direction is not checked, so keep it unit length yourself.
3. Call `sh4der_water_sample(waves, count, x, z, time, footprint, swell, ripple)`. Pass `footprint` as the distance between neighbouring vertices, in world units. The ocean demo passes the larger of its row and column steps. Pass `swell` and `ripple` as 1 for as authored.
4. The crest glow, from the ocean demo: `sh4der_sss_init` with tint (1.00, 0.58, 0.30), absorption (0.50, 0.13, 0.07), gain 0.25, wrap 0.0 and distortion 0.0. The crest's path runs from 4.4 at a trough to 0.4 at a crest top.

Header: [include/sh4der_water.h](../../include/sh4der_water.h). The crest glow's maths is in [Light through thin parts [sss]](sss.md); the water header only wraps it. Client: `demo/ocean.c` with the scene in `demo/ocean_scene.h`. Guide: [Genre guide: water and weather](../start-here/genre-water-and-weather.md), entry "Water waves [water]".

## What it does

The header is inline only. It makes no allocations and makes no PVR calls. It gives you numbers, and you draw them.

- **Waves** (`sh4der_water_sample`): adds up the wave table at a point (x, z) and a time, and returns the height and the two slopes as `sh4der_water_surface_t`. Swells change the height and the slopes. Ripples change the slopes only, so they bend the shading without moving the surface.
- **Normal** (`sh4der_water_normal`): the unit normal, with y up, from the slopes.
- **Reflection** (`sh4der_water_reflect`): the view ray mirrored about the normal. This is the direction to look up in your sky.
- **Fresnel** (`sh4der_water_fresnel`): the share of light that reflects rather than entering. About 2 % looking straight down, all of it at a grazing angle.
- **Crest glow** (`sh4der_water_crest_sss`): light that passes through a thin wave top toward the eye. It is a thin call into the sss header. `sh4der_water_transmit` is the plain absorption over a path.

Units are world units for lengths, seconds for time, and radians for phase. The surface lies in the x-z plane, with y up.

## When to use it

- **Use it** for a sea, a lake or a puddle, where the waves must roll and reflect the sky.
- **The mesh needs enough vertices** for the waves you want to see. The result is worked out per vertex, so a few large triangles smear the crest glow and the ripples.
- **A flat floor with no motion** does not need it.

## How to add it

What you need first: SH4ZAM linked (the water header calls it), your mesh's vertices in the x-z plane, and a sky texture to look the reflection up in.

### At load

1. Fill a table of `sh4der_water_wave_t`: a unit direction (`dx`, `dz`), `amplitude`, `wavelength` above 0, `speed`, `phase` in radians, and `ripple` (0 for a swell, nonzero for a ripple).
2. For the crest glow, fill one `sh4der_sss_t` for the water with `sh4der_sss_init(&sss, tint, absorption, gain, wrap, distortion)`.

### Each frame, for each vertex

1. `surf = sh4der_water_sample(waves, count, x, z, time, footprint, swell, ripple)`. Add `surf.height` to the vertex's height.
2. `sh4der_water_normal(surf, n)` gives the unit normal.
3. `view` is the unit vector from the vertex to the eye. The cosine `dot(n, view)`, clamped to 0 .. 1, goes to `sh4der_water_fresnel`.
4. `sh4der_water_reflect(n, view, refl)` gives the direction to look up in your sky. Map it to a texture coordinate with your own code.
5. For the glow, `sun` is the unit vector from the vertex to the sun. `crest` is 0 .. 1. The ocean demo derives it from the wave height. Then `sh4der_water_crest_sss(&sss, view, sun, n, crest, thin_path, thick_path, 1 - fresnel, visibility, glow)`. Pass `visibility` as 1 where the sun reaches and 0 in shadow.
6. Colour: the ocean demo weights the sky reflection by the Fresnel term, and the water body by one minus it. It adds the transmitted light on top.

### Static light

The sun is an input to every call. The crest glow and the sun shadow (visibility) follow a sun that moves, and the shadow is made again each frame while it is on: the ocean demo rebuilds its sun shadow every frame (`ocean_shadow_update` in `demo/ocean_scene.h`). A sun fixed at build time avoids that. See [static lights](../methods/static-lights.md).

### Code sketch

```c
#include "sh4der_water.h"

static const sh4der_water_wave_t waves[7] = {
    { 0.28f, 0.96f, 0.130f, 15.0f, 4.84f, 0.2f, 0 },   /* a long swell: ripple 0 */
    { -0.60f, 0.80f, 0.075f, 9.0f, 3.75f, 1.7f, 0 },
    { 0.80f, 0.60f, 0.038f, 5.4f, 2.90f, 4.0f, 0 },
    { -0.96f, 0.28f, 0.020f, 3.2f, 2.23f, 2.2f, 0 },
    { 0.28f, 0.96f, 0.0070f, 0.78f, 1.10f, 0.8f, 1 },
    { -0.60f, 0.80f, 0.0038f, 0.43f, 0.82f, 3.2f, 1 },
    { 0.80f, 0.60f, 0.0017f, 0.25f, 0.62f, 5.3f, 1 },
};
static sh4der_sss_t sss;

void water_setup(void) {                                 /* at load */
    const float tint[3] = { 1.0f, 0.58f, 0.30f }, absorb[3] = { 0.50f, 0.13f, 0.07f };
    sh4der_sss_init(&sss, tint, absorb, 0.25f, 0.0f, 0.0f);
}

/* One vertex. view and sun are unit vectors from the vertex. Returns the height to add to y. */
float water_vertex(float x, float z, float time, float footprint, const float view[3], const float sun[3],
                   float refl[3], float *fresnel, float glow[3]) {
    const sh4der_water_surface_t s = sh4der_water_sample(waves, 7, x, z, time, footprint, 1.0f, 1.0f);
    float n[3], d, crest;

    sh4der_water_normal(s, n);
    d = n[0] * view[0] + n[1] * view[1] + n[2] * view[2];
    *fresnel = sh4der_water_fresnel(d < 0.0f ? 0.0f : d > 1.0f ? 1.0f : d);
    sh4der_water_reflect(n, view, refl);
    crest = 0.34f + 3.4f * s.height;                     /* the demo's mapping of height to crest */
    crest = crest < 0.0f ? 0.0f : crest > 1.0f ? 1.0f : crest;
    sh4der_water_crest_sss(&sss, view, sun, n, crest, 0.4f, 4.4f, 1.0f - *fresnel, 1.0f, glow);
    return s.height;
}
```

## Settings that matter

The header has no tuning macros. The values below are the arguments you pass. The ocean demo's values are shown.

| Setting | Ocean demo value | What it does |
| --- | --- | --- |
| Wave table | 4 swells (`ripple` 0), 3 ripples (`ripple` 1) | The shape of the sea. Directions must be unit length; wavelengths above 0. |
| `footprint` | the larger vertex step | Waves shorter than 2 steps fade out, and waves of 6 steps or more are at full strength (both fixed in the header). 0 turns the fade off. |
| `swell`, `ripple` | 1 and 1, or 0 to switch one kind off | Gains for the two kinds of wave. 1 is as authored. |
| Tint, absorption | (1.00, 0.58, 0.30), (0.50, 0.13, 0.07) | The colour of the light entering, and how each channel fades along the path. |
| Gain, wrap, distortion | 0.25, 0.0, 0.0 | The overall strength, and the wrap and bend terms (see [Light through thin parts [sss]](sss.md)). |
| `thin_path`, `thick_path` | 0.4, 4.4 | The path at a crest top, and at a trough. A path of 1 passes exp(-absorption) of a channel (see the sss page). |

## Pitfalls

- **Height comes from the swells only.** Ripples change the slopes, so a ripple gives no movement of the surface. The ocean demo's sun shadow reads the four swells only, for that reason.
- **Units.** Lengths in world units, time in seconds, phase in radians. Mixed units give the wrong waves.
- **No NULL check.** `sh4der_water_sample` does not check the wave pointer. The table must hold `count` valid entries.
- **Bad waves are skipped quietly.** A wave with a wavelength of 0, below 0, or not finite is skipped. A direction that is not unit length is used as it is: the crests come closer together or further apart than the wavelength says, and the slopes change with it. Check your table.
- **Footprint.** Pass the spacing between neighbouring vertices. Too small a value shows shimmer far away. 0 turns the fade off.
- **Direction of the vectors.** `view` runs from the vertex to the eye, and `sun` from the vertex to the sun. Reversed, the glow shows on the wrong side. If the glow never fades with the sun in front, check the signs.
- **Visibility.** Without a shadow term, the glow shines through a shadowed wave. Pass 1 where the sun reaches and 0 in shadow.
- **Slivers.** A water grid sent as row strips has triangles with almost no screen area where far rows pile up, or where a crest folds one row over the next. The ocean demo sends each row through `sh4der_strip_rows_keep` and then `sh4der_strip_run` (see [Send checks [guard]](guard.md)).
- **Culling.** A run that starts on an odd triangle is wound the other way, so draw the water with culling off.
- **The sky lookup is yours.** The reflection direction must be mapped to your sky texture by your own code.

## Related

- [Light through thin parts [sss]](sss.md): the transmission maths that the crest glow calls.
- [Planar reflection [pl4nar]](pl4nar.md): a true mirror of the world, for a surface that must reflect what is around it.
- [Soft character shadows [sh4dow]](sh4dow.md): the sun over a height grid, which the ocean demo uses for its water shadows.
- [Send checks [guard]](guard.md): the slivers' cut and the zero-area check.
- [Genre guide: water and weather](../start-here/genre-water-and-weather.md), [What do you want to make?](../start-here/what-do-you-want.md).
