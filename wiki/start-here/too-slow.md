---
title: "When it is too slow: the cut ladder"
tags: [start, learning]
updated: 2026-12-06
sources: [include/sh4der_sqsend.h, include/sh4der_pl4nar.h, wiki/limits/frame-budget.md, wiki/limits/recommended-limits.md, wiki/methods/benchmarking.md, wiki/effects/pool.md, wiki/effects/spark.md, wiki/effects/tilecut.md, wiki/effects/trail.md, wiki/effects/glow.md, wiki/glossary.md, include/sh4der_pvrx.h, include/sh4der_tilecut.h, include/sh4der_pool.h, AGENTS.md]
---
# When it is too slow: the cut ladder

**What you will learn:** how to find out what makes a frame slow before you cut anything, which setting to cut at each step and what each cut costs in the picture, and which parts to leave alone.
**For:** anyone whose frame misses its target frame rate with this library, whatever the game.

Measure on a real Dreamcast, not an emulator. [Benchmarking](../methods/benchmarking.md) says what to record. The [glossary](../glossary.md) explains the terms.

## What it looks like

The frame rate drops, the picture stutters, or an effect that looked fine on its own slows the scene when it runs together with the others.

## 1. Measure before you cut

Do not cut anything yet. A guess about a slow frame is wrong more often than it is right. Take these numbers for the same stage of your program, with no button pressed:

- **Frame time.** The time of the whole frame on the console. Time the work with the SH-4's cycle counter, not with the nanosecond clock, because the nanosecond clock jumps forward by a fixed step each time its hardware timer starts over (a reload).
- **PVR time.** The render time of each pass, from `pvr_get_stats` (a KallistiOS call). Report it separately from the time your program spends waiting for the PVR.
- **SH-4 time.** The frame time minus the time spent waiting for the PVR. [Frame budget](../limits/frame-budget.md), section 1, says what each pair of numbers means.
- **Vertices and TA bytes.** The TA is the chip that takes your polygons. A textured vertex is sent as one 32-byte burst through the store queues (the SH-4's write buffers), and an untextured vertex is 16 bytes. So the TA bytes are 32 times the number of textured vertices plus 16 times the number of untextured ones.
- **The vertex buffer's peak.** KallistiOS's counter for the largest scene so far is `vtx_buffer_used_max`. Compare it with the size of the buffer.

Quote the mean of a stage, not its slowest frame. One slow frame says little.

## 2. The ladder: cheapest loss first

Each step names the setting or the pass to change, and what the picture loses. Walk down the ladder until the frame holds, and measure again after each step.

1. **Use the woken render-done wait wherever you wait every frame.** Render done is the moment the PVR finishes drawing a frame. The woken wait wakes your program at that moment, instead of at the next scheduler tick (the regular beat of the system clock that decides which program runs next).
   - Call `sh4der_pvrx_wait_hook(1)` after `pvr_init`. This is the wait hook: a small handler that the library adds to the PVR's render-done event, so a program that waits for it wakes at once.
   - Wait with `sh4der_pvrx_wait_idle`.
   - End every scene with `sh4der_pvrx_scene_finish`.

   The picture loses nothing. A wait that runs only one frame in six gains little, so check how often yours runs. See the [pvrx page](../effects/pvrx.md).
2. **Cut each render-target pass down to its own tiles** with the [tile-cut pass](../effects/tilecut.md). The picture loses nothing. Cut only when the library has found every tile table (the PVR's list of which tiles to work on, which KallistiOS builds at start-up), and wait for render done after each pass.
3. **Use fewer full-screen translucent layers** (glow, fog, a flash). The picture loses that layer's look. Each layer adds drawing time for the whole screen.
4. **Spread translucent quads and fans out. Never stack them in one tile** (a square of 32 by 32 pixels on the screen). The picture loses nothing if they are spread out (`include/sh4der_pool.h`).
5. **Drop trilinear filtering to bilinear, and drop a sharper mip bias back to none.** The picture loses smoothness between mip levels.
6. **Use a shorter draw distance, and less detail past a set distance.** The picture loses far detail, and far things in a mirror.
7. **Look up fewer per-vertex values.** Look up a value only for the vertices that need one. The far vertices lose their lookups. A lookup is the work that finds, for one vertex, the value it shows, such as the point in a mirror picture that it reflects.
8. **Give shadows a maximum distance, and fade them out before they reach it.** The picture loses the shadows of far objects. See the [shadow guide](../shadows/README.md).
9. **Limit light pools and halos by distance.** The picture loses lamp light that is far away.
10. **Turn a whole effect off** (the reflection, the shadow tiles). The picture loses that effect.

**A smaller target does not always save time.** A smaller render target always saves video memory, but the mirror pass may take about the same time at every size. Time your own mirror pass at each size before you shrink a target to gain speed.

## 3. What not to cut first

- **The send path.** The library's senders (the routines that write vertices straight to the chip) already write them in store-queue runs (batches sent through the SH-4's 32-byte store queues), but they have not been shown to be faster than `pvr_prim` ([store-queue sending](../methods/sq-vertex-submit.md)). Measure your own mesh before you change how it is sent.
- **Memory placement.** Keep the source and the destination of a copy apart. Two arrays whose addresses differ by a multiple of 16 KB share one cache entry, and a copy between them can be slow.
- **The HUD and overlays.** Send them early. When the vertex buffer is full, the end of the list is dropped with no message.
- **Mipmaps.** Keep them on. Turning them off makes a pass slower.
- **The render-done wait without the hook.** Without `sh4der_pvrx_wait_hook(1)`, the wait is KallistiOS's own. Turn the wait hook on where the wait runs every frame (step 1).

## 4. When the send is slow, not the fill

Check which part limits the frame before you cut:

- **SH-4 time is close to the frame time:** the SH-4 is the limit. Cut vertex work, at ladder steps 6 and 7.
- **PVR time is close to the frame time:** the PVR is the limit. Cut passes and fill (the cost of colouring the pixels that polygons cover), at steps 2 to 5.
- **The frame time is close to the SH-4 time plus the PVR time:** the program runs the two one after the other. Make them overlap, or cut one of them.

Sending costs time in proportion to the number of vertices, so check your own vertex count. A full vertex buffer can also freeze a frame on a bigger scene, so size the buffer from your largest scene.

## Related

- [Frame budget](../limits/frame-budget.md): the practices behind this page.
- [Recommended limits](../limits/recommended-limits.md): each limit and why it is kept.
- [When it looks wrong](looks-wrong.md): the picture-side problems.
- [Shadow guide](../shadows/README.md): choosing a shadow.
- The [maturity page](../status/maturity.md) lists how finished each part is.
