---
title: "When it looks wrong: symptom, cause, fix"
tags: [start, learning]
updated: 2026-12-06
sources: [AGENTS.md, README.md, include/sh4der_aosky.h, include/sh4der_look.h, include/sh4der_frame.h, include/sh4der_glow.h, include/sh4der_pool.h, include/sh4der_pl4nar.h, include/sh4der_softfade.h, include/sh4der_spark.h, include/sh4der_guard.h, include/sh4der_blade.h, include/sh4der_psm_raster.h, wiki/effects/pl4nar.md, wiki/effects/pool.md, wiki/effects/softfade.md, wiki/effects/aosky.md, wiki/effects/look.md, wiki/effects/glow.md, wiki/effects/spark.md, wiki/effects/guard.md, wiki/effects/blade.md, wiki/effects/ca.md, wiki/shadows/README.md, wiki/limits/frame-budget.md]
---
# When it looks wrong: symptom, cause, fix

**What you will learn:** how to find a picture problem from what you see, what usually causes it, what to do about it, and which page or header says more.
**For:** anyone whose effect runs but looks wrong, on the host picture or on the console.

Find the symptom, read the cause, then do the fixes in order. If none fits, turn the effect off and turn its parts on one at a time, so that the part that breaks the picture shows itself. Then read the [send checks](../effects/guard.md) page, because many "nothing draws" faults come from a bad triangle or a bad header.

## Nothing draws, or a stray line shows

### The console stops, or nothing draws

**What it looks like:** the picture freezes, or the rest of the list is missing. An emulator may carry on.
**Cause:** a polygon header was never compiled. Its command word is 0, and the PVR reads 0 as the end of the list.
**Fix:**
1. Test every header with `sh4der_poly_hdr_ok` before you draw with it.
2. Compile every header at load with `pvr_poly_compile`.

### A bright line shows where a fan or triangle should show nothing

**Cause:** a triangle with no screen area. A real console draws it as a bright line. An emulator draws nothing.
**Fix:** test each triangle with `sh4der_tri_area_ok` before you send it. See the [send checks](../effects/guard.md).

### The HUD or an inset is missing, and the end of the picture is cut

**Cause:** the TA vertex buffer is full. The TA is the chip that takes your polygons. When the buffer is full, the end of the list is dropped with no message, and KallistiOS does not report it.
**Fix:**
1. Send the HUD early, or give it its own room.
2. Watch the buffer's peak with `vtx_buffer_used_max`.
3. Send less, or give `pvr_init` a larger vertex buffer.

### The frame freezes on a bigger scene

**Cause:** most likely the vertex buffer is too small for your largest scene.
**Fix:** size the buffer from the largest scene you draw (read `vtx_buffer_used_max`). A bigger buffer takes video memory, so check how much is left. See [frame budget](../limits/frame-budget.md).

### A colour fringe does nothing, and there is no error

**Cause:** the setup could not get video memory. It returns 0 and gives `short_kb` (how many KB were short), and the effect is off.
**Fix:** print `short_kb` once, and check the free video memory with `pvr_mem_available()` after load. See the [colour fringe page](../effects/ca.md).

## Reflections

### The planar reflection is upright, empty or missing

**Cause:** an upright picture means the mirror step is missing. An empty one means the mirror pass is culled the wrong way round. A 0 from the target init or the view build means no layer is drawn, and nothing on the screen tells you.
**Fix:**
1. The world must show upside down in the target, with the horizon at the top. If it is upright, add the mirror.
2. If it is empty, reverse the cull in the mirror pass.
3. Test each return value.
4. Build the four view rows directly, with `sh4der_pl4nar_viewproj_rows`. The rows are one 4 by 4 matrix (a grid of numbers) that turns a world point into its place on the reflection picture. It already holds the camera, the projection and the mirror step together. Do not chain matrix calls.

The steps are in AGENTS.md under "pl4nar in an engine that has no normals", and in the [effect page](../effects/pl4nar.md).

### The reflection sits in the left part of a wider target

**Cause:** `SH4DER_PL4NAR_HAVE_RTT` is not set, or your KallistiOS has no `pvr_scene_begin_rtt`. The target is then 1,024 pixels wide.
**Fix:** set the flag, on a KallistiOS that has `pvr_scene_begin_rtt`.

## Light and shadow

### A light pool flickers, or it covers the car

**Cause:** a light pool (the patch of light a lamp throws on the ground) is a fan of triangles, a set that all meet at one centre point. A fan that lies on the road with no lift fights the road. A fan drawn before the road, or one that writes depth, covers things. A fan seen edge-on has no screen area and drops out.
**Fix:**
1. Lift the centre 2 to 4 cm off the ground, at car scale (a car about 4 m long in a world measured in metres). Scale the lift to your own world.
2. Draw after the road, and write no depth.
3. Test each triangle with `sh4der_tri_area_ok`.

### A light pool or beam pops in at the edge of its range

**Cause:** nothing fades it out.
**Fix:** call `sh4der_pool_reach_make` once per frame, then `sh4der_pool_reach_fade` for each lamp. Skip a lamp whose fade is 0. Multiply the pool's alpha and the halo's alpha by the fade.

### A shadow pops on or off as its caster moves

**Cause:** a shadow that is cut off at a hard distance pops.
**Fix:** fade its strength to nothing before that distance, using the distance fade (`include/sh4der_distfade.h`). Skip its work once its strength is nothing. The [distance fade](../effects/distfade.md) page and the [shadow guide](../shadows/README.md) cover this.

### A shadow is too dark, too faint, or darker on one side

**Cause:** there are two possible causes.
- (a) In the sky-occlusion pass ([aosky](../effects/aosky.md)), a caster that is not closed, or whose triangles are not all wound the same way, darkens one side wrongly. Winding is the direction (clockwise or anticlockwise) in which a triangle's corners are listed, as seen from its front. The shadow-map route (route B, where the SH-4 draws the depth map in RAM) accepts either winding.
- (b) The shadow-map route has no strength setting. `sh4der_psm_raster_lit` returns 1 for lit and 0 for shadowed, and your own code sets how dark the shadow is.

**Fix:** for the sky-occlusion pass, check that each caster is closed and wound one way, or mark an open one in its open array. The open array (`open`) holds one byte for each triangle: 1 marks a triangle whose caster is not closed, and both its sides are then drawn. It may be NULL, which marks none. Set the darkness in your own code.

### A glow ends in a hard line where it meets a wall

**Cause:** the library reads no depth. Soft edges fade only against the planes and rectangles that you name. They do not fade against a car or a curved shape.
**Fix:** name the wall with `sh4der_softfade_wall`. A wall is a flat rectangle that you describe to the library, and the light thins toward it. The library knows only the walls and planes you name, because it reads no depth. See the [softfade page](../effects/softfade.md).

## Screen effects

### The blur or glow has a grey cast, or the exposure drifts

**Cause:** a neutral frame turns grey, or the exposure drifts, in two cases. One is when the log and exp are SH4ZAM's fast forms (its quicker, less exact versions), which are not exact near 1. The other is a slow drift when the eye takes its own gain back out of the frame it reads, caused by the same inexact forms. The look effect has its own short series (a few terms of a maths sum, added up in a loop, that give a logarithm or an exponential) that fixes this (`include/sh4der_look.h`).
**Fix:** check a still frame with the eye held still (skip `sh4der_look_eye_step` for that frame). Give the step a frame read (the grid of samples taken from the picture on the screen). The exposure's gain is already in the read, and the exposure step takes it off by itself, so do not take it off yourself. Keep `sh4der_frame_degain` for readers such as the glow. See the [look page](../effects/look.md).

### A glow keeps brightening, feeds itself, or makes the HUD glow

**Cause:** the glow reads its own glow and gain back from the frame. A HUD that is brighter than the threshold glows like a lamp.
**Fix:** take the glow and the gain off the frame read (the grid of samples taken from the picture on the screen) with `sh4der_glow_unfeed` and `sh4der_frame_degain`. Keep the HUD under the threshold, or draw it after the glow. See the [glow page](../effects/glow.md).

## Sparks and blades

### Sparks are missing when many fly

**Cause:** the pool is full of quads marked KEEP (`SH4DER_SPARK_KEEP`, the flag that stops a quad being pushed out). A plain quad is then dropped, and the drop is counted.
**Fix:** give KEEP only to what must never be pushed out, such as a flash or a tracer. Read `dropped` in the pool.

### Sparks sit far behind the near geometry

**Cause:** the depth fields of the screen record do not match your world's depth. The screen record (`sh4der_spark_screen_t`) holds the centre of the picture, its focal length and two depth fields, `z_base` and `z_scale`, which set the depth value each spark is drawn with. They must match the depth values your world's vertices use (the PVR's 1/w value, see the [glossary](../glossary.md)).
**Fix:** build the record with `sh4der_spark_screen_make`, or set `z_base` and `z_scale` to match your world's depth values. A record built field by field must set both. A `z_scale` of 0 is read as 1.

### The glowing cable is dark, or every cable pulses in step

**Cause:** bad parameters make `sh4der_blade_prepare` return 0 and leave a dark frame. Separately, all the objects share one phase, so they pulse together. A phase is a number of ticks added to the tick, the counter that goes up 30 times a second (see the [glossary](../glossary.md)), which shifts an object's pulse in time.
**Fix:** check `sh4der_blade_params_valid` at load, and check the return of the prepare call each frame. Give each object its own phase: the shared tick plus 57 times the object's index.

## Related

- [Your first game scene](first-game-scene.md): the calls for three effects together.
- [When it is too slow](too-slow.md): the cut ladder for a frame that misses its target.
- [Recommended limits](../limits/recommended-limits.md): each limit and why it is kept.
- [What do you want to make?](what-do-you-want.md)
- The [maturity page](../status/maturity.md) lists how finished each part is.
