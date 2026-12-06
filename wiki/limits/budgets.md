---
title: Frame budgets
tags: [limits, budget]
updated: 2026-12-06
sources: [wiki/hardware/ledger-pvr.md, wiki/hardware/ledger-sh4.md, wiki/hardware/ledger-bus-dma.md, demo/psm/psm_send.h]
---
# Frame budgets

**What you will learn:** the measured costs of the basic operations, so that you can build a frame budget from them and add them up without fooling yourself.
**For:** a programmer deciding whether an effect fits in 33.3 ms (30 fps) or 16.7 ms (60 fps).

## How a frame is spent

The Dreamcast has two chips that do the work of a frame: the SH-4, its CPU, and the PVR, its graphics chip. They run at the same time. The SH-4 builds and sends the triangles for frame N+1 while the PVR renders frame N. So a frame costs roughly the **larger** of the two times, not their sum, as long as neither chip waits for the other.

Waits do happen. In the town demo, route A (the shadow method in which the PVR draws the shadow map) read SH-4 13.6 ms and PVR 15.9 ms, but it ran at 18 fps, about 55 ms a frame (see [scenes](scenes.md)). Where the rest of the time went is not yet known.

Budget each chip on its own, then check the frame rate on a console.

### Frames that wait

A frame can take longer than the work in it, because the program also waits. In the Full compare chain on a console test [c4], most of a frame was spent waiting. A later build, Shadow chain with measured edges [c4b], timed each wait on one console, in one run (PVR-104). The waits for the PVR to be ready for a new scene took 1 to 40 us. The waits for a render to finish took 36 ms of a 39 ms frame, and they ended 2.9 to 9.1 ms after the render itself had finished.

Shadow chain with polled waits [c4g] found the cause (PVR-117, one run). KallistiOS's `pvr_wait_render_done` puts the program to sleep and wakes it only on the system's 100 Hz timer tick, so it returned 2.9 to 9.9 ms after the PVR raised its render-done interrupt. In that test, when the program polled for the event instead (checked for it again and again), the wait ended 7 to 8 us after the interrupt, and the frame fell from 39.9 to 23.3 ms.

The library no longer polls. The render-done wait is KallistiOS's own sleeping wait, woken at once by the pvrx hook (`sh4der_pvrx_wait_hook`, described on [PVR extras](../effects/pvrx.md)). The hook adds a handler for the render-done interrupt that asks the scheduler to run the sleeping program straight away, so it does not wait for the next tick. No program checks a clock for render-done (errata K8). The owner made this decision on 2026-11-28. The woken wait has one console result: in the waitpoll test (build wp7), the frame of its T3 shape fell from 24.96 to 16.64 ms (MEASURED, one console, one run). The demos' own runs of the sleeping wait against the woken wait have not been run on a console (NOT RUN).

Read the PVR's render time from `pvr_get_stats`, not from a timer wrapped around the wait. Note that the cycle counter stops while the CPU sleeps (SH4-067).

![The frame waits in the Full compare chain on a console test and in the two builds that followed it](../images/frame-wait.svg)

What the picture shows (one console, 2026-11-25):

- In the Full compare chain on a console test [c4], a frame lasts 39.9 or 49.9 ms, while the SH-4 and PVR work inside it adds up to only 19.3 to 27.1 ms (MEASURED, PVR-090, PVR-091, PVR-101, PVR-094).
- In Shadow chain with measured edges [c4b], over 60 frames, the display's vertical blank (the 60 Hz signal that marks each screen refresh) was counted 2 or 3 times a frame. Frames lasted 29.9 or 39.9 ms (mean 39.2 ms, so not whole numbers of blanks). The three render-done waits took 36.2 of the 39.2 ms, ending 2.9 to 9.1 ms after their renders finished. The ready waits took 1 to 40 us, and polling them changed nothing (MEASURED).
- Shadow chain with polled waits [c4g] found the cause (Q53 CLOSED, PVR-117, MEASURED, one run). KallistiOS's sleeping `pvr_wait_render_done` wakes on the 100 Hz tick. For the three waits it woke 4,645, 2,929 and 9,940 us after the render-done interrupt, so the frame was 4.00 ticks long (39,909 us mean). With both waits polled in that test, the frame was 23,264 us, which is 42 % shorter. The library no longer uses the polled wait.
- Still OPEN: in that polled test, about 1 frame in 5 still takes 26.5 ms (Q69).

![Where the 16.7 ms goes in the town, route A, one view](../images/frame-budget-town.svg)

What the picture shows (the town, route A, one view, one console):

- The SH-4 takes 13.3 to 13.6 ms and the PVR takes 15.9 ms (MEASURED, read from the on-screen display, the HUD). Both are under 16.7 ms, yet the frame runs at 18 fps, which is about 55.6 ms a frame.
- The PVR's 15.9 ms splits into: the scene, 7.1 ms (MEASURED on route B, which draws the same scene); a map pass, about 3.2 ms; a shadow layer, about 3.1 ms (both ESTIMATE); and 2.5 ms that is OPEN, not yet explained.
- The SH-4's transform and send take about 5.6 to 6.7 ms (ESTIMATE from the unit costs below). The rest of its time is not broken down.
- No G2 work (traffic on the bus that reaches sound RAM) is in the frame.
- The wait that makes the frame long has not been timed in the town. In Shadow chain with measured edges [c4b] the same kind of wait sat in the three render-done waits, about 36 of 39.2 ms (MEASURED, one console). The cause was found in Shadow chain with polled waits [c4g] (Q53 CLOSED, PVR-117, MEASURED, one run): the sleeping `pvr_wait_render_done` wakes on the 100 Hz tick, and when polled that test's frame fell from 39.9 to 23.3 ms. When the town photos were taken, the town used the plain sleeping wait (FACT, from the code at the time), so it may have lost up to 10 ms a pass (ESTIMATE). The town program now turns the pvrx hook on, so its wait is woken at once; its sleeping-against-woken run has not been run on a console (NOT RUN). Even with the event polled in that test, 1 frame in 5 still took about 26.5 ms (OPEN, Q69).

## Unit costs (all MEASURED, one console)

Each row is one measured cost. Cycles are SH-4 clock cycles, us is microseconds and ns is nanoseconds. TA is the tile accelerator, the part of the PVR that takes the triangles you send. A tile is a 32 × 32 pixel square of the screen. AO is ambient occlusion, the darkening of corners and creases where little light arrives.

| Cost | Value | Ledger |
|---|---|---|
| PVR: an empty 640 × 480 frame | 3.15 ms | PVR-001 |
| PVR: one full-screen translucent layer, 640 × 480 | +3.1 ms each | PVR-002 |
| PVR: one full-screen translucent layer, drawn into a 320 × 240 target | +0.77 ms each (each pass has a floor of 3.2 ms) | PVR-004 |
| PVR: 256 sorted translucent triangles all in the same tile | 6.4 ms | PVR-009 |
| PVR: a 1024² texture shrunk 16 times, no mipmaps | 23.5 ms (21 times the cost of drawing it 1:1) | PVR-008 |
| SH-4 to TA: sending one vertex with `pvr_prim` | 260 ns | BUS-001 |
| SH-4 to TA: sending one vertex in a store-queue run (a batch written through the SH-4's two 32-byte write buffers) | 142 ns | BUS-003 |
| SH-4: `mat_transform`, one vertex, data in the cache | 13.16 cycles (0.066 us) | SH4-020 |
| SH-4: `mat_transform` also computing 1/w, data not in the cache | 42.86 cycles (two runs, one console) | SH4-050, SH4-065 |
| SH-4: `ksma_pvr_project`, one vertex, data in the cache | 21.15 cycles | SH4-023 |
| SH-4: `ksma_pvr_project`, arrays too large for the cache, placed apart | 58.1 to 61.7 cycles | SH4-023, SH4-048 |
| SH-4: one ray through a 64 × 64 height grid, data in the cache | about 22 cycles for each cell crossed, plus 71 to 76 cycles for each ray (two runs, one console) | SH4-052, SH4-059 |
| SH-4: one moving proxy shape against one receiver (a surface that receives the shadow), with early outs | 137.80 to 137.87 cycles (two runs, one console) | SH4-055, SH4-064 |
| SH-4: one ray against one triangle, data in the cache, with early outs | 33.16 cycles when the triangle is prepared for one shared ray direction; 62.49 cycles for any direction | SH4-066 |
| SH-4: one `timer_ns_gettime64` call | 92 cycles | SH4-056 |
| SH-4: the extra time KallistiOS's sleeping render-done wait takes after the render has finished | up to 10 ms for each pass (when the event was polled in that test instead: 7 to 8 us; the library now wakes the sleeping wait at once and does not poll) | PVR-117 |
| SH-4: the town's bake of the sun's shadows of static objects onto static surfaces | 152 ms for each sun position | SH4-070 |
| SH-4: one direction of sky AO, 1,164 caster triangles drawn on both sides (transform, test, send) | 1,824 us (about 522 ns for each vertex sent); one side about 1,278 us | SH4-071, SH4-072 |
| PVR: one direction of sky AO into a 256 × 256 target, both sides, combined as a depth union | 1,213 us, 68 KB of TA (one side about 753 us, 34 KB) | PVR-130 |
| SH-4 and PVR: sky AO (method 2) with K = 4 directions in the town | +10.0 ms of frame (SH-4 +9.8, PVR +1.4 mean) | PVR-135, SH4-073 |
| SH-4: tracing one AO bake ray against exact shapes, at load time | 1.85 to 2.41 us (64 rays for each vertex took 254 ms for 2,142 vertices) | SH4-076 |
| SH-4: applying one baked AO byte to each vertex when drawing | 32 to 44 ns for each vertex | SH4-077 |
| PVR: a 128 × 130 render target pass, 576 vertices | 3,268 us (the floor holds at this size) | PVR-140 |
| PVR: one textured multiply quad on screen | about 26 ns for each pixel (12,486 pixels, +324 us) | PVR-141 |
| SH-4: copying 1 MB through the store queues | 6.98 ms (150 MB/s) | SH4-030 |
| Uploading a 512 KB texture by DMA channel 2 (ch2) | 1.05 ms | BUS-011 |
| Copying 32 KB from video memory to RAM by PVR-DMA | 0.87 ms | BUS-021 |
| Copying 32 KB from sound RAM to RAM by G2 DMA | 6.5 ms | AICA-021 |

The SH-4 runs at 200 MHz, so 1 ms is about 200,000 cycles (SH4-001).

The render-target floor (3.2 ms for a pass, PVR-004) is not fixed. A target rendered through only the tiles it covers costs far less (PVR-092).

![The tile-list cut: a render target drawn through only the tiles it covers](../images/tile-list-cut.svg)

What the picture shows: drawing a target through only the tiles it covers took the 128 × 130 map pass from 3,312 to 375 us (20 tiles) and the 320 × 240 mask pass from 6,130 to 3,760 us (80 tiles), with the same picture (MEASURED, PVR-092, one console, 2026-11-25). The savings of 2.9 ms and 2.4 ms are arithmetic (ESTIMATE, PVR-093).

## Worked example (ESTIMATE)

Take a 30 fps frame with 20,000 TA vertices and two full-screen translucent effects:

- PVR: 3.15 + 2 × 3.1 = about 9.4 ms of fill, plus the scene's own textures and triangles.
- SH-4 send: 20,000 × 142 ns = 2.8 ms in store-queue runs, or 5.2 ms one vertex at a time.
- SH-4 transform: 20,000 × 13 cycles = 1.3 ms in the best case.

These totals are sums of measured unit costs, so the total is an ESTIMATE. Only a console run of the real frame is MEASURED.

## The TA's vertex buffer

When the program calls `pvr_init`, KallistiOS (KOS) gives the TA a vertex buffer of a fixed size; the town demo uses 1,024 KB. If a frame sends more than the buffer holds, the display list is corrupted (KOS pull request #1375, REPORTED).

The town demo therefore counts each frame's vertices before it sends them. Once the estimate passes 90 % of the buffer, it drops the far parts of the scene (it calls this "SHED") (`demo/psm/psm_send.h:17-21, 45`). The 90 % is a design choice, not a measured limit. The town's numbers are in [VID-011](../hardware/ledger-video.md).

## Video memory

The Dreamcast has 8 MB of video memory in all, shared by the frame buffers, the TA's buffers and the textures. The town demo had 4,554 KB free after `pvr_init` and 4,010 KB after loading, with two 1,024 KB vertex buffers (VID-012, MEASURED, boot logs). Another port (a program moved over from another platform) with different settings logged about 1.8 MB free (VID-004, REPORTED). The settings decide it, so print `pvr_mem_available()` after loading in your own program.

Each effect page lists its own video memory. The largest in this library are:

- The frame texture of ca (chromatic aberration): 640 KB at 640 × 480, and twice that for two textures (VID-001).
- The target of pl4nar (planar reflection): 64 KB at 256 × 128 with `pvr_scene_begin_rtt`, and 256 KB without it (VID-002).

## Related

- [Frame budget: practices](frame-budget.md)
- [Recommended limits](recommended-limits.md)
- [Scenes](scenes.md)
- [Benchmarking](../methods/benchmarking.md)
