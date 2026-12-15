---
title: "Genre guide: tools and safety"
tags: [start, guide, safety, tools, pvr, hardware]
updated: 2026-12-06
sources: [demo/psm/psm_dc.c, include/sh4der_guard.h, include/sh4der_waitrun.h, include/sh4der_fault.h, include/sh4der_tilecut.h, include/sh4der_pvrx.h, include/sh4der_ramp.h, include/sh4der_viewcull.h, include/sh4der_colour.h, include/sh4der_campath.h, include/sh4der_fxcam.h, include/sh4der_costsweep.h, include/sh4der_split.h, include/sh4der_frame.h, include/sh4der_core.h, tools/ao_bake_core.h, README.md, AGENTS.md, wiki/effects/guard.md, wiki/effects/fault.md, wiki/effects/tilecut.md, wiki/effects/pvrx.md, wiki/effects/waitrun.md, wiki/effects/ramp.md, wiki/effects/viewcull.md, wiki/effects/colour.md, wiki/effects/campath.md, wiki/effects/fxcam.md, wiki/effects/costsweep.md, wiki/effects/split.md, wiki/effects/frame.md, wiki/effects/core.md, wiki/effects/aobake.md, wiki/methods/small-world.md, wiki/methods/fault-catcher.md, include/sh4der_quaddiv.h, wiki/effects/quaddiv.md, include/sh4der_passcol.h, wiki/effects/passcol.md, include/sh4der_reset.h, wiki/effects/reset.md]
---
# Genre guide: tools and safety

**What you will learn:** which helpers stop a Dreamcast program from freezing or drawing stray lines, which ones save PVR time, and how to start each.
**For:** a programmer adding SH4DER-PVR to a Dreamcast project, and any agent that wires a helper into a client.

This guide is about safety and speed more than about pictures. Most of the parts here are small helpers. The [glossary](../glossary.md) explains the terms.

## What you can make

- **A build that does not freeze on the console.** A polygon header that was never built can stop a real Dreamcast while an emulator carries on. A triangle with no area draws a bright stray line. The send checks stop both.
- **A view of what drew each pixel.** Pass colours turn every tagged draw into one flat colour, so a pass that never drew or a draw in the wrong order shows at once, and a pixel read back names its draw.
- **A crash report.** The fault catcher puts the processor's registers and the frame's last state on the screen.
- **A cheaper small render target.** A mirror or a shadow tile is drawn only through the tiles it covers, so the PVR spends less time on it.
- **Plain helpers.** A 0 to 1 fade between two distances, a split screen you can move, and a frame read that knows which frame it saw.

## The effects

### Send checks [guard]

**What it looks like:** nothing on screen. A triangle with no area (its three points lie on one line) is dropped before it is sent.
**Use it when:** you build your own fans, rings, strips or full-screen quads.
**How to use it:** call `sh4der_tri_area_ok` on every triangle before you send it. Call `sh4der_poly_hdr_ok` on every polygon header before you draw with it. A header that was never compiled ends the list. The default area limit is `SH4DER_GUARD_MIN_AREA2` 1.0e-7.
**Read more:** [header](../../include/sh4der_guard.h), [effect page](../effects/guard.md).

### Crash and hang screen [fault]

**What it looks like:** a report that replaces the picture. It shows the kind of fault, the registers, and the frame's breadcrumbs (a small record of what the frame was doing).
**Use it when:** a test program dies and leaves nothing on the screen.
**How to use it:** call `sh4der_fault_init` after `pvr_init`, and call `sh4der_fault_beat` once per frame. A hang is reported after `SH4DER_FAULT_HANG_VBLANKS` 120 vertical blanks without a beat. Keep `SH4DER_FAULT_TEST` out of builds for players, because it forces faults.
**Read more:** [header](../../include/sh4der_fault.h), [effect page](../effects/fault.md), [the fault catcher method](../methods/fault-catcher.md).

### Reset buttons [reset]

**What it looks like:** nothing on screen until you use it. Holding A, B, X, Y and Start together on any controller ends the program, and the console goes back to dcload-ip.
**Use it when:** a program runs on a development console and has no way out of its own.
**How to use it:** include `sh4der_reset.h` after `<kos.h>` and call `sh4der_reset_install()` once at the top of `main`, after `suite_init` when the program has it. The reset turns the fault catcher off before it exits, so no exit screen is shown.
**Read more:** [header](../../include/sh4der_reset.h), [effect page](../effects/reset.md).

### Tile-cut pass [tilecut]

**What it looks like:** the picture stays the same, and the PVR takes less time for a small render target.
**Use it when:** a render target pass (a mirror, a shadow tile, a small map) covers only part of the screen.
**How to use it:** call `sh4der_tilecut_begin` before the pass and `sh4der_tilecut_end` after it. The tile table is the list, in video memory, that tells the chip which tiles of the screen to work on (a tile is a square of 32 by 32 pixels) and where their polygons are. KallistiOS builds it when `pvr_init` runs. Cut only when the library has found every tile table (`sh4der_tilecut_find` looks for them). Wait for render done (the moment the PVR has finished drawing) after every cut pass. Never cut a table while a render is still reading it. If a cut ends badly, call `pvr_shutdown` and then `pvr_init`.
**Starting settings:** `SH4DER_TILECUT_TABLES` 2, `SH4DER_TILECUT_MAX` 96 (the code refuses a bigger cut) and `SH4DER_TILECUT_TRIES` 3 (how many read-backs are made before a bad restore is reported).
**Read more:** [header](../../include/sh4der_tilecut.h), [effect page](../effects/tilecut.md).

### PVR extras [pvrx]

**What it looks like:** nothing on screen. It adds calls on top of KallistiOS's PVR driver: a render-done wait that wakes at once, a DMA copy of video memory to RAM, error counts, and a user clip (a rectangle that the PVR draws inside or outside of).
**Use it when:** your program waits for the PVR every frame, reads a render target back, or must know that a frame ran out of vertex memory.
**How to use it:** turn the wait hook on after every `pvr_init` with `sh4der_pvrx_wait_hook(1)`, and turn it off before every `pvr_shutdown`. The wait hook is a small handler that the library adds to the PVR's render-done event (the signal that the chip has finished drawing), so a program that waits for it wakes at once. Wait with `sh4der_pvrx_wait_idle`, and end every scene with `sh4der_pvrx_scene_finish`. The whole order is in AGENTS.md under "Call order: pvrx".
**Starting settings:** `SH4DER_PVRX_WAIT_US` 100000u is the timeout of the ready wait. `SH4DER_PVRX_DMA_US` 200000u is how long a download runs before it gives up.
**Read more:** [header](../../include/sh4der_pvrx.h), [effect page](../effects/pvrx.md).

### PVR DMA transfer queue [dmaq]

**What it looks like:** nothing on screen. Textures move between RAM and video memory while the game runs, for example a weapon's textures on a weapon change, without the CPU copying them.
**Use it when:** your game swaps textures in or out of video memory as it plays, and you want no copy running while vertices are sent.
**Try this first:** after `pvr_init` and `sh4der_pvrx_wait_hook(1)`, call `sh4der_dmaq_init()`. Begin and end every scene through `sh4der_pvrx_scene_begin` and `sh4der_pvrx_scene_finish`. For a swap, push a download of the old texture, then an upload of the new one into the same place, with `sh4der_dmaq_push`, and draw the texture again once the upload's done flag reads 1. Settings to start with: `SH4DER_DMAQ_CHUNK` 8192u (bytes per piece; a scene's begin waits for at most one piece) and `SH4DER_DMAQ_STALL_US` 50000u (a piece still running this long halts the queue).
**Read more:** [header](../../include/sh4der_dmaq.h), [effect page](../effects/dmaq.md).

### Divide by interpolation [quaddiv]

**What it looks like:** nothing on screen by itself. A few hundred divides come back from the graphics chip as numbers, for example the screen places of a floor grid's corners.
**Use it when:** the SH-4's time is short and a small render pass, and a wait for it, are affordable: screen places for a grid of points, or a batch of ratios.
**How to use it:** at load, make the function texture with `sh4der_quaddiv_texels`, compile `sh4der_quaddiv_hdr`, set a range with `sh4der_quaddiv_range` and place one triangle per divide with `sh4der_quaddiv_tri`. Each frame, `sh4der_quaddiv_pq` and `sh4der_quaddiv_set` for each number, render the target with dithering off, wait, download it with `sh4der_pvrx_vram_download`, and turn each pixel into an answer with `sh4der_quaddiv_t1` and `sh4der_quaddiv_answer`.
**Starting settings:** one pass on texture row 0: `SH4DER_QUADDIV_TW` 1024u steps across the range. For finer answers, the second pass with `SH4DER_QUADDIV_FINE` 8u: 8,192 steps. `SH4DER_QUADDIV_MARGIN` 0.001f keeps answers at the very edge of the range out.
**Read more:** [header](../../include/sh4der_quaddiv.h), [effect page](../effects/quaddiv.md).

### Pass colours [passcol]

**What it looks like:** the frame as solid blocks of colour, one per tagged draw: tag 1 red, 2 green, 3 yellow, 4 blue, 5 magenta, 6 cyan, 7 grey. Black is nothing drawn. A second view shows grey that gets brighter with each see-through layer.
**Use it when:** a pass seems to be missing, two pieces leave a gap, something draws over what it should not, or the translucent list costs too much in one place.
**How to use it:** keep each draw's polygon context, give each draw a number, and send its header through `sh4der_passcol_header` and its vertices through `sh4der_passcol_recs`. Switch the view with a button and call `sh4der_passcol_screen` when it changes. A read-back pixel gives its draw's number through `sh4der_passcol_id_of`.
**Starting settings:** `SH4DER_PASSCOL_ENABLE` 1 (0 for a build for players), `SH4DER_PASSCOL_LAYER_STEP` 16u (counts up to 15 layers), tags 1 to `SH4DER_PASSCOL_ID_MAX` 65534u.
**Read more:** [header](../../include/sh4der_passcol.h), [effect page](../effects/passcol.md).

### Timed run [waitrun]

**What it looks like:** a demo runs for 20 seconds, then the screen shows a page of frame times and two graphs.
**Use it when:** a live demo, started from the test disc's menu, needs a result that a person can photograph.
**How to use it:** call it once per frame. It records the frame times, then shuts the PVR down and shows the result pages.
**Starting settings:** `SH4DER_WAITRUN_SECONDS` 20 and `SH4DER_WAITRUN_SKIP` 20 frames.
**Read more:** [header](../../include/sh4der_waitrun.h), [effect page](../effects/waitrun.md).

### Distance ramp [ramp]

**What it looks like:** nothing on its own. It gives a strength from 0 to 1 that eases in between two distances.
**Use it when:** a shadow, a fog or a light should fade with the camera's distance.
**How to use it:** pick the two distances. For a loop over many points, prepare the ramp once with `sh4der_ramp_make`. Do not use it for a strength that the PVR must work out per pixel from a texture. There are no tuning macros.
**Read more:** [header](../../include/sh4der_ramp.h), [effect page](../effects/ramp.md).

### Off-screen skip [viewcull]

**What it looks like:** nothing on screen. Ground or objects that are wholly off the screen are left out before their points are placed.
**Use it when:** a ground window, a terrain grid or a list of boxed objects is placed again on every frame in which the camera turns.
**How to use it:**
1. Once per frame, prepare the view with `sh4der_viewcull_prepare`.
2. Test a grid with `sh4der_viewcull_grid`, or a box with `sh4der_viewcull_box`.
3. To test many spheres in one batch, use `sh4der_viewcull_sph_prepare`, then `sh4der_viewcull_grid_sph` or `sh4der_viewcull_sph_test`. Do this before you load your own matrix, because these calls use XMTRX (the SH-4's matrix registers).
4. Never read the clip or screen position of a point that is in a block the cull left out. Those points were not worked out this frame. A block is a square of 4 by 4 cells of the grid, and the cull keeps or drops a whole block at a time.
**Starting settings:** `SH4DER_VIEWCULL_BLOCK` 4 (blocks of 4 x 4 cells).
**Read more:** [header](../../include/sh4der_viewcull.h), [effect page](../effects/viewcull.md).

### Ground colours [colour]

**What it looks like:** nothing on screen. The colours are the same, byte for byte, as the plain-code version gives (`sh4der_colour_ground_c`, the same work written as a simple loop).
**Use it when:** thousands of ground vertices per frame get their colour from an occlusion byte and a shadow byte.
**How to use it:** make the two tables whenever the light changes. `lut_a` turns the occlusion byte (`ao`, the baked shading that says how shut in each point is) into a colour. `lut_s` turns the shadow byte (`lit`) into a colour. Then call `sh4der_colour_ground(out, ao, lit, lut_a, lut_s, n)` each frame. Keep the output aligned to 32 bytes. There are no tuning macros.
**Read more:** [header](../../include/sh4der_colour.h), [effect page](../effects/colour.md).

### Test camera walk [campath]

**What it looks like:** nothing on screen except the camera's walk: forward and back, a turn on the spot, or a circle. The walk is the same in every stage of a test.
**Use it when:** the cost of a test depends on where the camera is, and you must compare its stages frame by frame.
**How to use it:** before the walk runs, check it on the host (your PC, not the console) with `sh4der_campath_clear`. That check counts the frames where the camera is outside the floor rectangle, or inside one of the circles you give it (the blocked spots). A count of 0 means the walk is clear.
**Starting settings:** `SH4DER_CAMPATH_WALK` 0.12 m and `SH4DER_CAMPATH_TURN` 0.0733 rad per frame, the same in every stage. `SH4DER_CAMPATH_LEAD` 15 frames are held still at the start of each move and are not counted.
**Read more:** [header](../../include/sh4der_campath.h), [effect page](../effects/campath.md).

### Effect world camera for the scene [fxcam]

**What it looks like:** nothing of its own. The scene's ground and walls are drawn from the same camera as the rain, so drops fall behind a wall and in front of the street. The ground at your feet is cut off at the near plane instead of being dropped.
**Use it when:** a scene draws its own quads next to the effect world's particles, or a test walk drives the effect world's camera.
**How to use it:** call `sh4der_fxcam_pose` once per frame, from the pose of the test camera walk above (the camera's place and the way it faces, for that frame). Then call `sh4der_fxcam_quad` for each of the scene's quads. There are no tuning macros.
**Read more:** [header](../../include/sh4der_fxcam.h), [effect page](../effects/fxcam.md).

### Cost sweep [costsweep]

**What it looks like:** two result pages. They show each setting's frame time and the graphics chip's time for the effect alone, on each camera move, and they name the setting that stays inside the budget.
**Use it when:** you must pick a setting (a distance, a size, a count) that keeps one effect inside a time budget.
**How to use it:** run the reference setting first. It is the setting with the effect switched off and everything else on, and every other setting is measured against it. Freeze everything that moves except the camera, and keep the light fixed.
**Starting settings:** `SH4DER_COSTSWEEP_LO_US` 5000 and `SH4DER_COSTSWEEP_HI_US` 10000, the two ends of the budget in microseconds.
**Read more:** [header](../../include/sh4der_costsweep.h), [effect page](../effects/costsweep.md).

### Small world [world bound]

**What it looks like:** the shadow demo's square with its gates shut and a light fog on the far walls. The ground's shape and colours inside the walls do not change. The shadow map is fitted to the walls, so the shadow inside them is drawn from a different map.
**Use it when:** your level is a closed place, and its ground or shadow map reaches past the walls to where nobody can see.
**How to use it:** build the demo with `SQUARE=closed`, and set `PSM_WORLD_DEFAULT` to `PSM_WORLD_BOUND` in `demo/psm/psm_dc.c`. The walkable build of the shadow demo, which is compiled with `PSM_PLAYABLE` set, already does this. It does nothing on a scene that has no walls all round. The shadow demo also sets `PSM_BOUND_DIST_I` 10, which means a draw distance of 75 m with fog from 32 m. That is the demo's own choice (`demo/psm/psm_scene.h`), so set the draw distance that your level needs.
**Read more:** the shadow demo (`demo/psm/psm_scene.h`) and the [method page](../methods/small-world.md).

### Split screen [split]

**What it looks like:** the screen is cut in two by a divider, and each half shows its own look.
**Use it when:** you compare two looks side by side and the player moves the divider.
**How to use it:** start the divider at `sh4der_split_middle(SH4DER_SPLIT_COLS)`. Never send a hidden half.
**Starting settings:** `SH4DER_SPLIT_COLS` 20, `SH4DER_SPLIT_ROWS` 15 and `SH4DER_SPLIT_TILE` 32, for a 640 x 480 screen. `SH4DER_SPLIT_REPEAT` 6 is the number of frames between steps while a trigger is held down.
**Read more:** [header](../../include/sh4der_split.h), [effect page](../effects/split.md).

### Frame read [frame]

**What it looks like:** nothing on its own. It reads the picture on the screen back on a grid, and it stamps each frame so a reader knows which frame it saw.
**Use it when:** an effect must measure the finished picture, as exposure, glow or shafts do.
**How to use it:** the grid defaults are `SH4DER_FRAME_GRID_X` 80 and `SH4DER_FRAME_GRID_Y` 60. Do not read video memory pixel by pixel through the uncached address in a hot loop. Draw the stamp last, over everything. Do not read a render target that may be half drawn.
**Read more:** [header](../../include/sh4der_frame.h), [effect page](../effects/frame.md).

### Shared parts [core]

**What it looks like:** nothing on its own. It holds the shared parts that the other effects use: the feather (the soft edge every effect uses), the tube (a soft column of light that orbits the effect's axis), the blocker (a soft ball that travels round a spiral along that axis), the breath tracker (turns a pose's breathing into a value from 0, out, to 1, in) and the glint (a soft quad whose brightness depends on how far it is from the camera).
**Use it when:** you build an effect of your own from the shared pieces.
**How to use it:** call `sh4der_breath_push` once per frame for each body, and call `sh4der_ramp_colours` once at load.
**Read more:** [header](../../include/sh4der_core.h), [effect page](../effects/core.md).

### Bake tool [ao-bake]

**What it looks like:** nothing on the console. On your PC it writes one shading byte for each vertex: ambient occlusion, a number for how shut in from the open sky a point is.
**Use it when:** you bake corner shading into a level before the Dreamcast build.
**How to use it:** the tool fires 64 rays from each vertex. These settings control it:

| Setting | Value | What it means |
|---|---|---|
| `AOB_R` | 2.5 metres | How far a ray reaches. |
| `AOB_PUSH` | 0.02 metres | How far off the surface a ray starts. |
| `AOB_INSIDE` | 0.25 | The share of back-facing hits on a closed triangle that marks a point as inside. |

For a road, use a 10 m reach at a scale of `AOB_R` / 10. Fill a point that sits inside a solid from its neighbours (`aob_fill`), or bake it inside its own triangles (`aob_at_in`). Never ship the tool in a console build.
**Read more:** [header](../../tools/ao_bake_core.h) (under tools/, not include/), [effect page](../effects/aobake.md#the-pc-bake-tool-toolsao_bake_coreh). The console's own load-time bake is a different routine on the same page: [Baked Ambient Occlusion: Boxes, Spheres and Ground](../effects/aobake.md).

## Which to pick

- Always: send checks, on every triangle and every header you build.
- A program that dies with nothing on screen: crash and hang screen.
- A small render target pass: tile-cut pass. Your own wait every frame: PVR extras.
- A distance fade: distance ramp. Less work when the camera turns: off-screen skip.
- Choosing a setting by cost: cost sweep, together with the test camera walk.
- A pass that is missing, a gap or a wrong draw order: pass colours.

## Pitfalls

- A triangle with no screen area draws as a bright line on a real console, and an emulator draws nothing. An emulator therefore hides this fault.
- A polygon header that was never compiled has a command word of 0, which means end of list. Everything after it is lost.
- Cutting a tile table while a render still reads it corrupts the picture. Wait for render done first.
- While the pvrx hook is on, finish every scene through `sh4der_pvrx_scene_finish`.

## Try this first

This recipe adds send checks [guard] to one fan or ring. When it works, a ring seen edge-on has no bright stray lines across it.

1. Include `sh4der_guard.h` in the file that sends the triangles. It pulls in `sh4der_core.h`, so the library's `include` folder must be on the include path. SH4ZAM (the SH-4 maths library) must be linked, as KallistiOS says. Using the library means following its [licence and credit](license-and-credit.md) rule.
2. At load, compile every polygon header that the program draws with, using KallistiOS's `pvr_poly_compile`. A header that was never compiled is all zeros.
3. In a debug build, call `sh4der_poly_hdr_ok` on each header's eight 32-bit words before you draw with it. A 0 means the header was never compiled.
4. For each triangle of the ring, turn its three points into view space (x right, y up, z forward and positive in front). Call `sh4der_tri_area_ok(a, b, c, near_z, SH4DER_GUARD_MIN_AREA2)`. Send the triangle when it returns 1, and count the ones you drop. A point behind `near_z` also returns 1, so clip those triangles before this check.
5. Run it on a console. Turn the camera until you look straight along one of the spokes (the radial lines that split the ring into its pieces, like the spokes of a wheel). No bright line should cross the ring, and the drop count should change as you turn.

The steps follow the same order that the other effects use, which the [call orders](call-orders.md) page sets out. The [maturity page](../features.md) lists how finished each part is.

## Related

- [What do you want to make?](what-do-you-want.md)
- [Effect index](../effects/README.md)
- [Recommended limits](../limits/recommended-limits.md)
- [Glossary](../glossary.md)
- [Licence and credit](license-and-credit.md)
- [Demo guide](demo-guide.md)
- [The fault catcher method](../methods/fault-catcher.md)
