---
title: "When it looks wrong: symptom, cause, fix"
tags: [start, learning]
updated: 2026-12-06
sources: [AGENTS.md, README.md, include/sh4der_pool.h, include/sh4der_pl4nar.h, include/sh4der_softfade.h, include/sh4der_spark.h, include/sh4der_guard.h, include/sh4der_blade.h, include/sh4der_psm_raster.h, wiki/effects/pl4nar.md, wiki/effects/pool.md, wiki/effects/softfade.md, wiki/effects/aosky.md, wiki/effects/look.md, wiki/effects/glow.md, wiki/effects/spark.md, wiki/effects/guard.md, wiki/effects/blade.md, wiki/effects/ca.md, wiki/shadows/README.md, wiki/limits/frame-budget.md]
---
# When it looks wrong: symptom, cause, fix

**What you will learn:** how to find a picture problem from what you see: the usual cause, what to do, and the page or header that says more.
**For:** anyone whose effect runs but looks wrong, on the host picture or on the console.

Find the symptom, read the cause, then do the fixes in order. If none fits, turn the effect off and turn on one part at a time, so the part that breaks the picture shows itself. Then read the [send checks](../effects/guard.md) page, because many "nothing draws" faults come from a triangle or a header.

## Nothing draws, or a stray line shows

### The console stops, or nothing draws

**What it looks like:** the picture freezes or the rest of the list is missing. An emulator may carry on.
**Cause:** a polygon header was never compiled. Its command word is 0, which means end of list.
**Fix:**
1. Test every header with `sh4der_poly_hdr_ok` before you draw with it.
2. Compile every header at load with `pvr_poly_compile`.

### A bright line shows where a fan or triangle should be nothing

**Cause:** a triangle with no screen area. A real console draws it as a bright line. An emulator draws nothing.
**Fix:** test each triangle with `sh4der_tri_area_ok` before you send it. See the [send checks](../effects/guard.md).

### The HUD or an inset is missing, and the end of the picture is cut

**Cause:** the TA vertex buffer is full. The end of the list is dropped with no message, and KallistiOS does not report it.
**Fix:**
1. Send the HUD early, or give it its own room.
2. Watch the buffer's peak with `vtx_buffer_used_max`.
3. Send less, or give `pvr_init` a larger vertex buffer.

### The frame freezes on a bigger scene

**Cause:** likely the vertex buffer is too small for the largest scene.
**Fix:** size the buffer from the largest scene you draw (`vtx_buffer_used_max`). A bigger buffer takes video memory, so check what is left. See [frame budget](../limits/frame-budget.md).

### A colour fringe does nothing, and there is no error

**Cause:** the setup could not get video memory. It returns 0 and gives `short_kb`, and the effect is off.
**Fix:** print `short_kb` once, and check free video memory with `pvr_mem_available()` after load. See the [colour fringe page](../effects/ca.md).

## Reflections

### The planar reflection is upright, empty or missing

**Cause:** upright means no mirror. Empty means the mirror pass is culled the wrong way round. A 0 from the target init or the view build draws no layer, with no error on the screen.
**Fix:**
1. The world must show upside down in the target, horizon at the top. If it is upright, put the mirror in.
2. If it is empty, reverse the cull in the mirror pass.
3. Test each return value.
4. Build the view rows directly. Do not chain matrix calls.

Steps are in AGENTS.md under "pl4nar in an engine that has no normals", and in the [effect page](../effects/pl4nar.md).

### The reflection sits in the left part of a wider target

**Cause:** `SH4DER_PL4NAR_HAVE_RTT` is not set, or the KallistiOS has no `pvr_scene_begin_rtt`. The target is then 1,024 pixels wide.
**Fix:** set the flag where `pvr_scene_begin_rtt` exists.

## Light and shadow

### A light pool flickers, or it covers the car

**Cause:** a fan lying on the road with no lift fights the road. A fan drawn before the road, or one that writes depth, covers things. A fan seen edge-on has no screen area and drops out.
**Fix:**
1. Lift the centre 2 to 4 cm off the ground.
2. Draw after the road, and write no depth.
3. Test each triangle with `sh4der_tri_area_ok`.

### A light pool or beam pops in at the edge of its range

**Cause:** nothing fades it.
**Fix:** call `sh4der_pool_reach_make` once a frame, then `sh4der_pool_reach_fade` for each lamp. Skip a lamp whose fade is 0, and multiply the pool's alpha and the halo's by the fade.

### A shadow pops on or off as its caster moves

**Cause:** a shadow cut off at a hard distance pops.
**Fix:** fade its strength to nothing before that distance with the distance fade (`include/sh4der_distfade.h`), and skip its work once it is nothing. The [distance fade](../effects/distfade.md) and the [shadow guide](../shadows/README.md) cover this.

### A shadow is too dark, too faint, or darker on one side

**Cause:** (a) in the sky-occlusion pass ([aosky](../effects/aosky.md)), a caster that is not closed, or not wound one way, darkens one side wrongly. The shadow-map route takes either winding. (b) The shadow-map route has no strength setting: `sh4der_psm_raster_lit` returns 1 for lit and 0 for shadowed, and your code sets how dark that is.
**Fix:** for the sky-occlusion pass, check that each caster is closed and wound one way, or mark an open one in its open array. Set the darkness in your own code.

### A glow ends in a hard line where it meets a wall

**Cause:** the library reads no depth. Soft edges fade against the planes and rectangles you name, and not against a car or a curved shape.
**Fix:** name the wall with `sh4der_softfade_wall` (the plane route). See the [softfade page](../effects/softfade.md).

## Screen effects

### The blur or glow has a grey cast, or the exposure drifts

**Cause:** a neutral frame turns grey, or the exposure drifts, when the log and exp are SH4ZAM's fast forms (not exact near 1), or when the eye divides its own gain back out. The look's own short series are the library's fix (`include/sh4der_look.h`).
**Fix:** check a still frame with the eye held, and give the step a read with the gain taken off. See the [look page](../effects/look.md).

### A glow keeps brightening, feeds itself, or makes the HUD glow

**Cause:** the glow reads its own glow and gain back from the frame. A HUD brighter than the threshold glows like a lamp.
**Fix:** take the glow and the gain off the read with `sh4der_glow_unfeed` and `sh4der_frame_degain`. Keep the HUD under the threshold, or draw it after the glow. See the [glow page](../effects/glow.md).

## Sparks and blades

### Sparks are missing when many fly

**Cause:** the pool is full of KEEP quads. A plain quad is then dropped, and counted.
**Fix:** give KEEP only to what must never be pushed out, such as a flash or a tracer, and read `dropped` in the pool.

### Sparks sit far behind the near geometry

**Cause:** the screen record's depth fields do not match your world's depth key.
**Fix:** build the record with `sh4der_spark_screen_make`, or set `z_base` and `z_scale` to match your key. A record built field by field must set both. A zero `z_scale` reads as 1.

### The glowing cable is dark, or every cable pulses in step

**Cause:** bad parameters make `sh4der_blade_prepare` return 0 and leave a dark frame. All objects share one phase.
**Fix:** check `sh4der_blade_params_valid` at load, and the prepare return each frame. Give each object its own phase: the tick plus 57 times its index.

## Related

- [Your first game scene](first-game-scene.md): the calls for three effects together.
- [When it is too slow](too-slow.md): the cut ladder for a frame that misses its target.
- [Recommended limits](../limits/recommended-limits.md): each limit and why it is kept.
- [What do you want to make?](what-do-you-want.md)
- How far each part has been proven is on the [maturity page](../status/maturity.md).
