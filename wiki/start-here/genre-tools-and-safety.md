---
title: "Genre guide: tools and safety"
tags: [start, guide, safety, tools, pvr, hardware]
updated: 2026-12-06
sources: [include/sh4der_guard.h, include/sh4der_waitrun.h, include/sh4der_fault.h, include/sh4der_tilecut.h, include/sh4der_pvrx.h, include/sh4der_ramp.h, include/sh4der_viewcull.h, include/sh4der_colour.h, include/sh4der_campath.h, include/sh4der_fxcam.h, include/sh4der_costsweep.h, include/sh4der_split.h, include/sh4der_frame.h, include/sh4der_core.h, tools/ao_bake_core.h, README.md, AGENTS.md, wiki/effects/guard.md, wiki/effects/fault.md, wiki/effects/tilecut.md, wiki/effects/pvrx.md, wiki/effects/waitrun.md, wiki/effects/ramp.md, wiki/effects/viewcull.md, wiki/effects/colour.md, wiki/effects/campath.md, wiki/effects/fxcam.md, wiki/effects/costsweep.md, wiki/effects/split.md, wiki/effects/frame.md, wiki/effects/core.md, wiki/effects/ao-bake.md, wiki/methods/small-world.md, wiki/methods/fault-catcher.md]
---
# Genre guide: tools and safety

**What you will learn:** which helpers stop a Dreamcast program from freezing or drawing stray lines, which ones save PVR time, and how to start each.
**For:** a programmer adding SH4DER-PVR to a Dreamcast project, and any agent that wires a helper into a client.

This genre is about safety and speed more than about pictures. Most parts here are small helpers. The [glossary](../glossary.md) explains the terms.

## What you can make

- **A build that does not freeze on the console.** A polygon header that was never built can stop a real Dreamcast while an emulator carries on, and a triangle with no area draws a bright stray line. The send checks stop both.
- **A crash report.** The fault catcher puts the registers and the frame's last state on screen.
- **A cheaper small target.** A mirror or a shadow tile, drawn through the tiles it covers, costs the PVR less time.
- **Plain helpers.** A 0 to 1 fade between two distances, a movable split screen, and a frame read that knows which frame it saw.

## The effects

### Send checks [guard]

**What it looks like:** nothing on screen. A triangle with no area (its three points lie on one line) is dropped before it is sent.
**Use it when:** you build your own fans, rings, strips or full-screen quads.
**How to use it:** call `sh4der_tri_area_ok` on every triangle before you send it, and `sh4der_poly_hdr_ok` on every polygon header before you draw with it. A header that was never compiled ends the list. The default area limit is `SH4DER_GUARD_MIN_AREA2` 1.0e-7.
**Read more:** [header](../../include/sh4der_guard.h), [effect page](../effects/guard.md).

### Crash and hang screen [fault]

**What it looks like:** a report that replaces the picture: the fault's kind, the registers, and the frame's breadcrumbs (a small record of what the frame was doing).
**Use it when:** a test image dies and leaves nothing on the screen.
**How to use it:** call `sh4der_fault_init` after `pvr_init`, and `sh4der_fault_beat` once a frame. A hang is reported after `SH4DER_FAULT_HANG_VBLANKS` 120 vertical blanks without a beat. Keep `SH4DER_FAULT_TEST` out of builds for players, because it forces faults.
**Read more:** [header](../../include/sh4der_fault.h), [effect page](../effects/fault.md), [the fault catcher method](../methods/fault-catcher.md).

### Tile-cut pass [tilecut]

**What it looks like:** the picture stays the same, and the PVR takes less time for a small render target.
**Use it when:** a render target pass (a mirror, a shadow tile, a small map) covers part of the screen.
**How to use it:** begin a cut with `sh4der_tilecut_begin` before the pass and end it with `sh4der_tilecut_end` after. Cut only when every table has been found. Wait for render done after every cut pass, and never cut a table while a render reads it. On a bad end, call `pvr_shutdown` and `pvr_init`.
**Starting settings:** `SH4DER_TILECUT_TABLES` 2, `SH4DER_TILECUT_MAX` 96 (the code refuses a bigger cut) and `SH4DER_TILECUT_TRIES` 3 (read-backs before a bad restore is reported).
**Read more:** [header](../../include/sh4der_tilecut.h), [effect page](../effects/tilecut.md).

### PVR extras [pvrx]

**What it looks like:** nothing on screen. It adds calls over KallistiOS's PVR driver: a render-done wait that wakes at once, a DMA copy of video memory to RAM, error counts, and a user clip (a rectangle the PVR draws inside or outside).
**Use it when:** your program waits for the PVR every frame, reads a render target back, or must know a frame ran out of vertex memory.
**How to use it:** turn the hook on after every `pvr_init` with `sh4der_pvrx_wait_hook(1)`, and off before every `pvr_shutdown`. Wait with `sh4der_pvrx_wait_idle`, and end every scene with `sh4der_pvrx_scene_finish`. The whole order is in AGENTS.md under "Call order: pvrx".
**Starting settings:** `SH4DER_PVRX_WAIT_US` 100000u is the timeout of the ready wait. `SH4DER_PVRX_DMA_US` 200000u is how long a download runs before it gives up.
**Read more:** [header](../../include/sh4der_pvrx.h), [effect page](../effects/pvrx.md).

### Timed run [waitrun]

**What it looks like:** a demo runs for 20 seconds, then the screen shows a page of frame times and two graphs.
**Use it when:** a live demo started from the suite disc's menu needs a result a person can photograph.
**How to use it:** call it once a frame; it records the frame times, then shuts the PVR down and shows the pages.
**Starting settings:** `SH4DER_WAITRUN_SECONDS` 20 and `SH4DER_WAITRUN_SKIP` 20 frames.
**Read more:** [header](../../include/sh4der_waitrun.h), [effect page](../effects/waitrun.md).

### Distance ramp [ramp]

**What it looks like:** nothing on its own. It gives a strength from 0 to 1 that eases in between two distances.
**Use it when:** a shadow, a fog or a light should fade with the camera's distance.
**How to use it:** pick the two distances. For a loop over many points, prepare the ramp once with `sh4der_ramp_make`. Do not use it for a strength the PVR must work out per pixel from a texture. There are no tuning macros.
**Read more:** [header](../../include/sh4der_ramp.h), [effect page](../effects/ramp.md).

### Off-screen skip [viewcull]

**What it looks like:** nothing on screen. Ground or objects wholly off the screen are left out before their points are placed.
**Use it when:** a ground window, a terrain grid or a list of boxed objects is placed again every frame the camera turns.
**How to use it:** prepare the view once a frame with `sh4der_viewcull_prepare`, then test a grid with `sh4der_viewcull_grid` or a box with `sh4der_viewcull_box`. To test many spheres in one batch, use `sh4der_viewcull_sph_prepare`, then `sh4der_viewcull_grid_sph` or `sh4der_viewcull_sph_test`, before you load your own matrix (they use XMTRX). Never read a placed value of a point in a block that was left out.
**Starting settings:** `SH4DER_VIEWCULL_BLOCK` 4 (4 x 4 cells a block).
**Read more:** [header](../../include/sh4der_viewcull.h), [effect page](../effects/viewcull.md).

### Ground colours [colour]

**What it looks like:** nothing on screen: the same colours to the byte as the plain loop.
**Use it when:** thousands of ground vertices a frame get their colour from an occlusion byte and a shadow byte.
**How to use it:** make the two tables when the light changes, then call `sh4der_colour_ground(out, ao, lit, lut_a, lut_s, n)` each frame. Keep the output on 32 bytes. There are no tuning macros.
**Read more:** [header](../../include/sh4der_colour.h), [effect page](../effects/colour.md).

### Test camera walk [campath]

**What it looks like:** nothing on screen but the camera's walk: forward and back, a turn on the spot, a circle, the same in every stage of a test.
**Use it when:** a test's cost depends on where the camera is, and its stages must be compared frame by frame.
**How to use it:** check the walk on the host with `sh4der_campath_clear` before it runs.
**Starting settings:** `SH4DER_CAMPATH_WALK` 0.12 m and `SH4DER_CAMPATH_TURN` 0.0733 rad a frame, the same in every stage. `SH4DER_CAMPATH_LEAD` 15 frames are held at each move's start and not counted.
**Read more:** [header](../../include/sh4der_campath.h), [effect page](../effects/campath.md).

### Effect world camera for the scene [fxcam]

**What it looks like:** nothing of its own: the scene's ground and walls drawn from the same camera as the rain, so drops fall behind a wall and in front of the street, and the ground at your feet is cut, not dropped.
**Use it when:** a scene draws its own quads next to the effect world's particles, or a test walk drives the effect world's camera.
**How to use it:** call `sh4der_fxcam_pose` once a frame from the walk's pose, then `sh4der_fxcam_quad` for each of the scene's quads. There are no tuning macros.
**Read more:** [header](../../include/sh4der_fxcam.h), [effect page](../effects/fxcam.md).

### Cost sweep [costsweep]

**What it looks like:** two result pages: each setting's frame time and its effect's own graphics-chip time on each camera move, and the setting that stays inside the budget.
**Use it when:** you must pick a setting (a distance, a size, a count) that keeps one effect inside a time budget.
**How to use it:** run the reference setting first, with everything that moves frozen but the camera and the light fixed.
**Starting settings:** `SH4DER_COSTSWEEP_LO_US` 5000 and `SH4DER_COSTSWEEP_HI_US` 10000, the budget's two ends in microseconds.
**Read more:** [header](../../include/sh4der_costsweep.h), [effect page](../effects/costsweep.md).

### Small world [world bound]

**What it looks like:** the shadow demo's square with its gates shut and a light fog on the far walls. The ground's shape and colours inside the walls are unchanged; the shadow map is fitted to the walls, so the shadow inside them is drawn from a different map.
**Use it when:** your level is a closed place, and its ground or shadow map reaches past the walls where nobody can see.
**How to use it:** build the demo with `SQUARE=closed` and set `PSM_WORLD_DEFAULT` to `PSM_WORLD_BOUND` in `demo/psm/psm_dc.c` (the playable town build does this). It does nothing on a scene without walls all round. The shadow demo also sets `PSM_BOUND_DIST_I` 10, which is draw distance 75 m with fog from 32 m. That is the demo's own choice (`demo/psm/psm_scene.h`), so set the draw distance your level needs.
**Read more:** the shadow demo (`demo/psm/psm_scene.h`) and the [method page](../methods/small-world.md).

### Split screen [split]

**What it looks like:** the screen is cut in two by a divider, and each half shows its own look.
**Use it when:** you compare two looks side by side and the player moves the divider.
**How to use it:** start the divider at `sh4der_split_middle(SH4DER_SPLIT_COLS)`. Never send a hidden half.
**Starting settings:** `SH4DER_SPLIT_COLS` 20, `SH4DER_SPLIT_ROWS` 15 and `SH4DER_SPLIT_TILE` 32, for a 640 x 480 screen. `SH4DER_SPLIT_REPEAT` 6 is the frames between steps while a trigger is held.
**Read more:** [header](../../include/sh4der_split.h), [effect page](../effects/split.md).

### Frame read [frame]

**What it looks like:** nothing on its own. It reads the picture on the screen back on a grid, and stamps each frame so a reader knows which frame it saw.
**Use it when:** an effect must measure the finished picture, as exposure, glow or shafts do.
**How to use it:** the grid defaults are `SH4DER_FRAME_GRID_X` 80 and `SH4DER_FRAME_GRID_Y` 60. Do not read video memory pixel by pixel through the uncached address in a hot loop. Draw the stamp last, over everything, and do not read a render target that may be half drawn.
**Read more:** [header](../../include/sh4der_frame.h), [effect page](../effects/frame.md).

### Shared parts [core]

**What it looks like:** nothing on its own. It holds the shapes and helpers the other effects share: the feather, the tube and blocker shapes, the breath tracker and the glint.
**Use it when:** you build an effect of your own from the shared pieces.
**How to use it:** call `sh4der_breath_push` once a frame for each body, and `sh4der_ramp_colours` once at load.
**Read more:** [header](../../include/sh4der_core.h), [effect page](../effects/core.md).

### Bake tool [ao-bake]

**What it looks like:** nothing on the console. On your PC it writes one shading byte a vertex: ambient occlusion, a number for how much a point is shut in from the open sky.
**Use it when:** you bake corner shading into a level before the Dreamcast build.
**How to use it:** it fires 64 rays a vertex, with `AOB_R` 2.5 metres as the reach, `AOB_PUSH` 0.02 metres as the start off the surface, and `AOB_INSIDE` 0.25 as the share of back hits on a closed triangle that marks a point as inside. For a road, use a 10 m reach at a scale of `AOB_R` / 10. Fill a point that sits inside a solid from its neighbours (`aob_fill`), or bake it inside its own triangles (`aob_at_in`). Never ship the tool in a console build.
**Read more:** [header](../../tools/ao_bake_core.h) (under tools/, not include/), [effect page](../effects/ao-bake.md). The console's own load-time bake is a different routine: [Baked corner shading [aobake]](../effects/aobake.md).

## Which to pick

- Always: send checks, on every triangle and every header you build.
- A program that dies with nothing on screen: crash and hang screen.
- A small render target pass: tile-cut pass. Your own wait every frame: PVR extras.
- A distance fade: distance ramp. Less work when the camera turns: off-screen skip.
- Choosing a setting by cost: cost sweep, with the test camera walk.

## Pitfalls

- A triangle with no screen area draws as a bright line on a real console, and an emulator draws nothing, so an emulator hides this fault.
- A polygon header that was never compiled has a command word of 0, which means end of list. Everything after it is lost.
- Cutting a tile table while a render still reads it corrupts the picture. Wait for render done first.
- Finish every scene through `sh4der_pvrx_scene_finish` while the pvrx hook is on.

## Try this first

This recipe adds send checks [guard] to one fan or ring. When it works, a ring seen edge-on has no bright stray lines across it.

1. Include `sh4der_guard.h` in the file that sends the triangles. It pulls in `sh4der_core.h`, so the library's `include` folder must be on the include path, and SH4ZAM (the SH-4 maths library) must be linked, as KallistiOS says. Using the library means following its [licence and credit](license-and-credit.md) rule.
2. At load, compile every polygon header the program draws with, using KallistiOS's `pvr_poly_compile`. A header that was never compiled is all zeros.
3. In a debug build, call `sh4der_poly_hdr_ok` on each header's eight 32-bit words before you draw with it. A 0 means the header was never compiled.
4. For each triangle of the ring, turn its three points into view space (x right, y up, z forward and positive in front). Call `sh4der_tri_area_ok(a, b, c, near_z, SH4DER_GUARD_MIN_AREA2)`, send the triangle on a 1, and count the drops. A point behind `near_z` also returns 1, so clip those triangles before this check.
5. Run it on a console. Turn the camera until you look along a spoke. No bright line should cross the ring, and the drop count should move as you turn.

The steps follow the shape shared in the [call orders](call-orders.md) page. AGENTS.md has no "Call order: guard" section, because the checks are part of that shape. How far each part has been proven is on the [maturity page](../status/maturity.md).

## Related

- [What do you want to make?](what-do-you-want.md)
- [Effect index](../effects/README.md)
- [Recommended limits](../limits/recommended-limits.md)
- [Glossary](../glossary.md)
- [Licence and credit](license-and-credit.md)
- [Demo guide](demo-guide.md)
- [The fault catcher method](../methods/fault-catcher.md)
