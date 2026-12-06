---
title: "When it is too slow: the cut ladder"
tags: [start, learning]
updated: 2026-12-06
sources: [wiki/limits/frame-budget.md, wiki/limits/recommended-limits.md, wiki/methods/benchmarking.md, wiki/effects/pool.md, wiki/effects/spark.md, wiki/effects/tilecut.md, wiki/effects/trail.md, wiki/effects/glow.md, wiki/glossary.md, include/sh4der_pvrx.h, include/sh4der_tilecut.h, include/sh4der_pool.h, AGENTS.md]
---
# When it is too slow: the cut ladder

**What you will learn:** how to find out what makes a frame slow before you cut anything, which setting to cut at each step and what each cut costs in the picture, and which parts to leave alone.
**For:** anyone whose frame misses its target frame rate with this library, whatever the game.

Measure on a real Dreamcast, not an emulator. [Benchmarking](../methods/benchmarking.md) says what to record. The [glossary](../glossary.md) explains the terms.

## What it looks like

The frame rate drops, the picture stutters, or an effect that looked fine alone slows the scene when it runs with the others.

## 1. Measure before you cut

Do not cut anything yet. A guess about a slow frame is wrong more often than right. Take these numbers for the same stage, with no key pressed:

- **Frame time.** The whole frame on the console. Time the work with the cycle counter, not the nanosecond clock, which steps forward at each reload.
- **PVR time.** The render time of each pass from `pvr_get_stats`, a KallistiOS call. Report it apart from your waits.
- **SH-4 time.** The frame less the PVR waits. [Frame budget](../limits/frame-budget.md), section 1, says what each pair of numbers means.
- **Vertices and TA bytes.** The TA is the chip that takes your polygons. A textured vertex is one 32-byte store-queue burst and an untextured one is 16 bytes, so the TA bytes are 32 times the textured count plus 16 times the untextured count.
- **The vertex buffer's peak.** KallistiOS's largest-scene counter, `vtx_buffer_used_max`, sits against the buffer size.

Quote a segment's mean, not its largest frame. One slow frame says little.

## 2. The ladder: cheapest loss first

Each step names the setting or the pass and what the picture loses. Walk down the ladder until the frame holds, and measure again after each step.

1. **Use the woken render-done wait where you wait every frame.** Call `sh4der_pvrx_wait_hook(1)` after `pvr_init`, wait with `sh4der_pvrx_wait_idle`, and end every scene with `sh4der_pvrx_scene_finish`. The picture loses nothing. A wait that runs only one frame in six gains little, so check how often yours runs. See the [pvrx page](../effects/pvrx.md).
2. **Cut each render-target pass to its own tiles** with the [tile-cut pass](../effects/tilecut.md). The picture loses nothing. Cut only when every table is found, and wait for render done after each pass.
3. **Use fewer full-screen translucent layers** (glow, fog, a flash). The picture loses that layer's look. Each one adds drawing time for the whole screen.
4. **Spread translucent quads and fans. Never stack them in one tile.** The picture loses nothing if they are spread (`include/sh4der_pool.h`).
5. **Drop trilinear to bilinear, and a sharper mip bias back to none.** The picture loses smoothness between mip levels.
6. **Use a shorter draw distance, and less detail past a distance.** The picture loses far detail, and far things in a mirror.
7. **Look up fewer per-vertex values.** Look up only what needs one. The far vertices lose their lookups.
8. **Give shadows a maximum distance**, and fade them out before it. The picture loses the shadows of far casters. See the [shadow guide](../shadows/README.md).
9. **Limit light pools and halos by distance.** The picture loses lamp light far away.
10. **Turn a whole effect off** (the reflection, the shadow tiles). The picture loses that effect.

**Target size is not on this ladder for time.** A smaller render target saves video memory, but the mirror pass takes about the same PVR time at each size. Measure before you shrink it for speed.

## 3. What not to cut first

- **The send path.** The library's senders already write vertices in store-queue runs, but no speed gain over `pvr_prim` is proven for them ([store-queue sending](../methods/sq-vertex-submit.md)). Measure your own mesh before you change how it is sent.
- **Placement.** Keep a copy's source and destination apart. Two arrays a multiple of 16 KB apart share one cache entry and can make a copy slow.
- **The HUD and overlays.** Send them early. A full vertex buffer drops the end of the list with no message.
- **Mipmaps.** Keep them on. Turning them off costs time on a pass.
- **The render-done wait without the hook.** Without `sh4der_pvrx_wait_hook(1)`, the wait is KallistiOS's own. Turn the hook on where the wait runs every frame (step 1).

## 4. When the send is slow, not the fill

Check which bound holds the frame before you cut:

- **SH-4 time close to the frame time:** the SH-4 is the bound. Cut vertex work at ladder steps 6 and 7.
- **PVR time close to the frame time:** the PVR is the bound. Cut passes and fill (steps 2 to 5).
- **Frame near the SH-4 time plus the PVR time:** the program runs the two one after the other. Overlap them, or cut one.

Sends cost by count, so check your own vertex count. A full buffer can also freeze a frame on a bigger scene. Size the buffer from your largest scene.

## Related

- [Frame budget](../limits/frame-budget.md): the practices behind this page.
- [Recommended limits](../limits/recommended-limits.md): each limit and why it is kept.
- [When it looks wrong](looks-wrong.md): the picture-side problems.
- [Shadow guide](../shadows/README.md): choosing a shadow.
- How far each part has been proven is on the [maturity page](../status/maturity.md).
