---
title: "Genre guide: shadows and depth"
tags: [guide, genre, shadows, effect]
updated: 2026-12-06
sources: [wiki/STRUCTURE.md, wiki/effects/names.md, wiki/start-here/what-do-you-want.md, wiki/start-here/call-orders.md, wiki/glossary.md, wiki/effects/psm.md, wiki/effects/ao.md, wiki/effects/aobake.md, wiki/effects/aosky.md, wiki/effects/sh4dow.md, wiki/effects/distfade.md, wiki/shadows/psm-routes.md, README.md (the psm, ao, aobake, aosky and sh4dow sections), include/sh4der_psm.h, include/sh4der_psm_raster.h, include/sh4der_psm_pvr.h, include/sh4der_psm_a.h, include/sh4der_ao.h, include/sh4der_aobake.h, include/sh4der_aosky.h, include/sh4der_distfade.h, include/sh4der_aolook.h, include/sh4dow_dc.h, AGENTS.md]
---
# Genre guide: shadows and depth

**What you will learn:** which shadow or depth effect fits your picture, what each one looks like, and the settings to start from.
**For:** a programmer on a Dreamcast project who wants sun or lamp shadows, darker corners, or soft shadows on a character.

A shadow map is a picture drawn from the light. A point is in shadow when something sits between it and the light. The graphics chip (the PVR, see the [glossary](../glossary.md)) cannot compare depths one pixel at a time, so this library draws the map in two ways and places it with one set of maths. Several effects darken corners with no map at all. Fake focus blur [focus] and light through thin parts [sss] are on the other genre guides. The [names list](../effects/names.md) links all of them.

## What you can make

- A sun's shadow of cars, characters and props on a road or a floor.
- A shadow that falls on a model itself, for a few low-detail casters.
- Dark creases where walls meet floors, baked at load so the frame pays nothing for them.
- A faint contact shadow under props on flat ground, and soft shadows on a character's limbs.
- A blob shadow under a car, and a lamp's pool of light on the ground ([pool](../effects/pool.md)).

The [demo guide](demo-guide.md) says what each scene shows.

## Which one do I want?

| Effect | What it does | Pick it when |
|---|---|---|
| [Perspective shadow map: placement](../effects/psm.md) | Places a sun's shadow map so the ground near a low camera gets sharp shadows | A sun or moon lights ground the camera sees from low down |
| [Perspective shadow map drawn by the PVR](../effects/psm-route-a.md) | The graphics chip draws the shadows of up to four moving objects onto the ground. Objects do not shadow themselves | Characters move on a floor and the CPU has little time to spare |
| [Perspective shadow map drawn by the SH-4, with self-shadowing](../shadows/psm-routes.md) | The CPU draws the map and compares depths, so objects cast shadows on themselves as well as on the ground | A few low-detail objects must shadow themselves, under a light that stays still |
| [Shadow fade by distance](../effects/distfade.md) | Fades the ground shadow out before a set distance and skips the ground past it | The shadow drawn by the PVR costs too much far from the camera |
| [Baked ambient occlusion](../effects/aobake.md) | Darkens corners and contact areas once at load, in the vertex colours | The scenery does not move |
| [Ambient occlusion](../effects/ao.md) | Darkens creases by the angle between faces at build time, or hollows read from the finished picture | You bake models at build time, or want darkening with no bake |
| [Sky ambient occlusion](../effects/aosky.md) | Darkens flat ground under props that block the sky | You already draw a sun shadow map with the PVR |
| [Soft character shadows](../effects/sh4dow.md) | A character's limbs shade its body softly, and a soft patch sits under each foot | A few characters are near the camera |
| [Light pools](../effects/pool.md) | A fading pool of light under a lamp, or a dark blob under a car | The ground is too coarse to light at each vertex |

If the sun moves or you have a time of day, use the map drawn by the PVR. If the sun stays still and you want things to shadow themselves, use the map drawn by the SH-4. Settings and the reasons are in [static lights](../methods/static-lights.md).

## The effects

### Sun shadow map [psm]

**What it looks like:** a sun's or moon's shadow on ground seen at a low angle, sharper near the camera for the same map size.
**Use it when:** a directional light, such as a sun or a moon, lights ground that the camera sees from low down.
**Where it is:** [header](../../include/sh4der_psm.h) and [effect page](../effects/psm.md). This is the placement: where the map sits over the scene, and one matrix that turns a world point into its place on the map. The drawing routes are the next effects.
**Starting settings:**
- `SH4DER_PSM_BIAS_A` 0.02 (metres) and `SH4DER_PSM_BIAS_B` 1.5 (texels).
- `warp_near` 4 m, the argument to `sh4der_psm_build_warp`, raised above the render's 0.3 m near plane.
- Give the shadow a range, and keep the casters (the objects that throw a shadow) inside the map's square. An infinite range with all casters in a whole town is too much for the frame.

### Moving shadows drawn by the PVR [psm_a]

**What it looks like:** a few characters' shadows on a patch of ground from one sun or other directional light, each able to fade in or out; no shadow of a body on itself.
**Use it when:** up to four people or animals move on a floor and the main CPU has little to spare.
**Where it is:** [header](../../include/sh4der_psm_a.h) and [effect page](../effects/psm-route-a.md).
**Starting settings:** `SH4DER_PSM_A_SIZE` 128, `SH4DER_PSM_A_CASTERS` 4, `SH4DER_PSM_A_TRIS` 2200, `SH4DER_PSM_A_SQUARE_M` 8.0.

### Shadow map on the SH-4 [psm_raster]

**What it looks like:** a shadow that falls on the model itself as well as on the ground, with one light value per vertex.
**Use it when:** a few low-detail casters must shade themselves over ground with dense vertices.
**Where it is:** [header](../../include/sh4der_psm_raster.h). See the [PSM routes page](../shadows/psm-routes.md) and the [psm effect page](../effects/psm.md).
**Starting settings:**
- A 256 x 256 map, 128 KB of RAM, is a good start (the shadow demo's size). A 128 x 128 map, 32 KB, is the smaller choice.
- `SH4DER_PSM_RASTER_TEXEL_MAX` 5.0 (metres): the largest texel size the bias follows. A texel is one dot of the map.
- `SH4DER_PSM_RASTER_STEP` 0: the default row fill.
- `SH4DER_PSM_RASTER_SPLIT` 0: 1 moves the clip (cutting off the part of a triangle that sticks out of the map) and the texel fill (writing each dot of the map) into two separate functions, which the main code calls, and gives a triangle that lies wholly inside the map a short path with no clip. The map bytes are the same.
- `SH4DER_PSM_RASTER_UNIFORM` 0: 1, with SH4ZAM, checks a batch of ground points against a uniform (sun) map. Each point is multiplied once by the map's matrix (a grid of 4 by 4 numbers), which lands it straight on its texel, with no divide and no square root for each point. The bytes match the point-by-point compare, except where a point lies on a texel's edge or a depth step.

### Shadow map drawn by the PVR [psm_pvr]

**What it looks like:** a flat dark shadow laid on the ground as a multiply. The casters do not shadow themselves.
**Use it when:** the casters are separate from the receivers, such as cars on a road.
**Where it is:** [header](../../include/sh4der_psm_pvr.h), the [PSM routes page](../shadows/psm-routes.md) and the [psm effect page](../effects/psm.md). The route A pass in [include/sh4der_psm_a.h](../../include/sh4der_psm_a.h) is the render target pass and the layer. The layer is the ground drawn a second time, with the shadow picture as its texture and multiplied over the screen, so the shadow lies flat and dark on the ground.
**Starting settings:**
- `SH4DER_PSM_PVR_MAX_TRIS` 10: the most triangles one world triangle may be cut into.
- `SH4DER_PSM_PVR_UV_GRID` 5: the number of test points along each side of a triangle in the error probe. The probe is `sh4der_psm_pvr_uv_error`: it measures, in texels, how far the graphics chip's blending of the lookup across each triangle is off. A perspective map wants fine ground cells near the camera.
- A 128 x 128 target to start (`SH4DER_PSM_A_SIZE` 128). The shadow demo's largest route A target is 256 x 256 (128 KB of video memory).

### Corner darkening look [aolook]

**What it looks like:** the creases and corners of baked corner shading are clearly darker, open surfaces unchanged.
**Use it when:** you baked corner shading and cannot see it on screen in sun.
**Where it is:** [header](../../include/sh4der_aolook.h) and [effect page](../effects/aolook.md).
**Starting settings:** `SH4DER_AOLOOK_STRONG` (the share squared, where the share is the 0 to 1 amount of baked darkening: 0 is fully dark and 1 is unchanged); `SH4DER_AOLOOK_DEEP` if it still does not show up on screen. Apply it where the table of ambient light is made (the table that turns each baked byte into the light a vertex keeps), not to the baked bytes.

### Shadow fade by distance [distfade]

**What it looks like:** the ground shadow is the same near you and thins out over the last few metres before a distance; past it there is no shadow, and the far ground costs the graphics chip nothing for it.
**Use it when:** a shadow laid over the ground as a layer (route A, the PVR's map) costs too much fill far from the camera.
**Where it is:** [header](../../include/sh4der_distfade.h) and [effect page](../effects/distfade.md).
**Starting settings:**
- `SH4DER_DISTFADE_FEATHER` 5.0 m.
- Pick a reach nearer than the farthest ground you draw. The reach is the distance from the eye where the shadow is gone. A cell wholly past it is left out, so a reach beyond the farthest ground saves nothing. A reach of about 50 m is the frame budget's chosen figure ([frame budget](../limits/frame-budget.md)). The layer is at full strength up to the reach less the 5 m feather, so at a 50 m reach it is full to about 45 m and gone at 50 m. The feather is the 5 m stretch over which the shadow fades out, ending at the reach. A small walled place wants a shorter one.
- Only on a shadow with no self-shadow (route A): a self-shadow would fade out too.

### Corner darkening [ao]

**What it looks like:** creases and corners are a little darker, so a model reads as solid.
**Use it when:** you bake a crease into vertex colour at build time, or want a cavity cue on the finished frame: a rough darkening of creases, drawn over the picture from the frame before.
**Where it is:** [header](../../include/sh4der_ao.h) and [effect page](../effects/ao.md).
**Starting settings:**
- `SH4DER_AO_CREASE_K` 0.5: a full concave crease keeps half its colour.
- `SH4DER_AO_SCR_K` 0.5 sets how dark the cue goes: at full strength a pixel is multiplied by 1 minus this. `SH4DER_AO_SCR_ENGAGE` 0.2 is the least a pixel must be brighter than the pixels above it, as a share of its own brightness, before anything is darkened.
- `SH4DER_AO_SCR_GRID_X` 80 and `SH4DER_AO_SCR_GRID_Y` 60: the grid the look effect reads.

### Baked corner shading [aobake]

**What it looks like:** a soft dark band where a wall meets a floor, and under a box, in the scenery's own vertex colour.
**Use it when:** the geometry is static. The bake runs once at load, so a moving object needs a new bake and is not a fit.
**Where it is:** [header](../../include/sh4der_aobake.h), [effect page](../effects/aobake.md) and the host test `test/aobake_test.c`.
**Starting settings:**
- `SH4DER_AOBAKE_RAYS` 64: rays per point. Fewer is faster and rougher.
- `SH4DER_AOBAKE_REACH` 3.0 (metres): how far a ray looks for an occluder.
- `SH4DER_AOBAKE_PUSH` 0.02 (metres): how far off its surface a ray starts.

### Sky shading [aosky]

**What it looks like:** a faint dark patch on flat ground under props, drawn as extra copies of the sun's shadow.
**Use it when:** the sun's shadow already goes into a target and the receiver is flat ground. It does not darken walls or moving things.
**Where it is:** [header](../../include/sh4der_aosky.h) and [effect page](../effects/aosky.md).
**Starting settings:**
- 4 directions, one side of closed casters (only the faces that turn one way are drawn; a closed caster is one whose surface has no holes), with `sh4der_aosky_header(h, 0)` (plain blending). `SH4DER_AOSKY_DIRS_MAX` 8 is the cap.
- `SH4DER_AOSKY_FLOOR` 0.5: what is left of the ground's light with every direction blocked.

### Soft character shadows [sh4dow]

**What it looks like:** a character's limbs cast soft dark columns along the light, and two small cones of shadow sit under its feet.
**Use it when:** a few characters near the camera need soft shadows.
**Where it is:** `include/sh4dow_dc.h`, `src/sh4dow_dc.c` and `src/sh4dow_foot.c`, with the heightfield sun in `include/sh4dow_heightfield.h`. Effect page: [sh4dow](../effects/sh4dow.md). Credit and use rules: [licence and credit](license-and-credit.md).
**Starting settings:**
- `SH4DOW_COLUMN_MAX` 32: the columns one frame's state holds, about 4.3 KB.
- `SH4DOW_DARK` 0.65 sets how dark the shade gets.
- `SH4DOW_FOOT_RANGE` 20 and `SH4DOW_FOOT_RANGE_FADE` 2: the foot cone is whole to 18 and gone at 20. These are in reference units (1 unit = 3.048 m); `sh4dow_foot_params_scale` carries them to yours.

### Light pools [pool]

**What it looks like:** a fading round pool of light on the ground under a lamp, a cone of light ahead of a car, or a soft dark blob under a car.
**Use it when:** the ground is too coarse to light corner by corner.
**Where it is:** [header](../../include/sh4der_pool.h) and [effect page](../effects/pool.md).
**Starting settings:** a disc of 10 triangles for a lamp and 8 for a blob shadow, a wedge of 2 to 4, `SH4DER_POOL_REACH` 60 and `SH4DER_POOL_FADE_W` 10; a blob shadow is black at alpha 0.50 by day, 0.25 at night.

## Recipe: baked corner shading [aobake]

It runs once at load, so the frame pays little for it.

1. Include `sh4der_aobake.h` from the library's `include` folder. Its maths uses SH4ZAM, a separate maths library that the build links (on a PC build, the software version of its maths). Keep the [credit notice](license-and-credit.md).
2. At load, fill a `sh4der_aobake_occl_t` with your boxes (`sh4der_aobake_box_t`: `lo` and `hi`, the two corners of the box) and spheres (`sh4der_aobake_sph_t`: `c`, the centre, and `r`, the radius), their counts, `ground` 1 and `ground_y` the floor's height.
3. Call `sh4der_aobake_rays(dirs, 64)` into a `float dirs[64][3]` array you own. Then call `sh4der_aobake_bytes(&occl, p, n, count, dirs, 64, SH4DER_AOBAKE_REACH, SH4DER_AOBAKE_PUSH, out, tick)` over your static vertices and their unit normals, with an optional tick function that is called every 64 vertices (a call that tells the system the bake is still running). Run it at load, not in a frame.
4. Keep the bytes (255 open, 0 closed). Each frame, multiply the ambient light at each vertex by `sh4der_aobake_open(byte, 0)`, a 0 to 1 share (0 is fully dark, 1 is no change).
5. The wall-and-floor corners, and the ground under a box, should read darker than open floor. A vertex sunk inside a box reads black. In direct sun with colour the effect is hard to see: `sh4der_aolook.h` makes it show up on screen.
6. If a frame feels slower with the bytes in use, the bake is probably running inside the frame instead of at load.

The steps are in the header's top comment. The [call orders](call-orders.md) page explains the shape the call orders share.

## Related

- [What do you want to make?](what-do-you-want.md)
- [PSM routes](../shadows/psm-routes.md), for the two drawing routes
- [Static lights](../methods/static-lights.md): keep the sun and lamps still
- [Small world](../methods/small-world.md): cut a walled place down to the walls
- [effect index](../effects/README.md)
- [recommended limits](../limits/recommended-limits.md)
- [glossary](../glossary.md)
- [licence and credit](license-and-credit.md)
- [demo guide](demo-guide.md)
