---
title: "PVR Extensions"
tags: [effect, pvrx, pvr, wait, dma, clip, tools]
updated: 2026-12-06
sources: [include/sh4der_pvrx.h, src/sh4der_pvrx.c, src/sh4der_pvrx_wrap.c, test/pvrx_test.c, "AGENTS.md (Call order: pvrx, Waiting for the PVR)"]
---
# PVR Extensions

**What you will learn:** what this layer adds on top of KallistiOS's PVR driver (KallistiOS is the operating system the Dreamcast programs run on), which calls to make and in what order, and what each setting does.
**For:** a programmer whose program waits for the PVR every frame, reads a render target back, or wants to know whether the tile accelerator ran out of room in a frame.

> **In plain words.** The PowerVR chip (the PVR) draws the picture in the background. Before the program reuses the memory the picture lives in, it has to wait until the chip says "done". KallistiOS's wait for that goes to sleep, and the scheduler (the part of KallistiOS that decides which code runs next) wakes it on its next tick. Reading KallistiOS's source, that tick delay can leave a frame waiting for up to a tick after the picture is already finished. This layer adds a handler to the "picture done" interrupt, and that handler also tells the scheduler to run the sleeping program at once. The layer also adds four things. It can copy video memory into ordinary RAM, using the PVR's DMA (direct memory access, a copy the hardware makes without the CPU doing the work). It counts six error events of the tile accelerator (the part that takes the triangles), and four of them mean it ran out of room. It reads which revision of Holly (the larger chip that holds the PowerVR2 graphics core and the logic for the system bus) the console has. And it gives a safe way to change the screen clip. It is a layer: it calls KallistiOS and edits none of its files.

## What it looks like

Nothing shows on the screen. The layer is meant to save frame time for a program that waits for a render target every frame: its wait is woken as soon as the picture is done, instead of on the next scheduler tick. The other calls give a program numbers it can read, a copy of video memory, a clip change, or a way to see which revision of the chip it is on.

| Part | Calls | What it gives you |
|---|---|---|
| The wake-up wait | `sh4der_pvrx_wait_hook`, `sh4der_pvrx_wait_idle`, `sh4der_pvrx_wait_render_done_poll`, `sh4der_pvrx_scene_finish` | The program sleeps, and the layer's handler wakes it as soon as the picture is done |
| The spinning ready wait | `sh4der_pvrx_wait_ready_poll` | The program checks the clock in a loop until the PVR takes a new scene, or a timeout passes |
| Download | `sh4der_pvrx_vram_download` and its `_start`, `_busy`, `_end` parts | A copy of video memory into RAM, made by the PVR's DMA |
| Upload | `sh4der_pvrx_vram_upload` and its `_start`, `_busy`, `_end` parts | A copy of RAM into video memory (a texture) by the same DMA, while the CPU does other work. NOT RUN on a console |
| Error counts | `sh4der_pvrx_ta_errors_hook`, `sh4der_pvrx_ta_errors`, `sh4der_pvrx_ta_since`, `sh4der_pvrx_ta_overflow` | Counts of the six tile accelerator error events, and a flag that says when memory ran out |
| Revision | `sh4der_pvrx_revision`, `sh4der_pvrx_revision_name` | The Holly revision, read from two registers |
| Clip | `sh4der_pvrx_clip_set`, `sh4der_pvrx_clip_tiles` | A change of the user clip inside an open list |

## How to add it

Get the waits right first. The wait that ends a frame stays KallistiOS's own sleeping wait. The hook is this layer's handler on the picture-done interrupt (the signal the PVR sends when it has finished drawing). You switch it on with `sh4der_pvrx_wait_hook(1)`, and while it is on, it wakes the sleeping wait at once. Nothing here checks a clock to learn whether the picture is done. The one exception is `sh4der_pvrx_wait_ready_poll`, covered under Variants below. It loops until the PVR takes a new scene, not until the picture is finished.

1. **After every `pvr_init`** (and after any later `pvr_init`), call `sh4der_pvrx_wait_hook(1);`. Any non-zero value turns the hook on. The call returns 1 when the hook is live. It returns 0 when there was no handler to chain on (the PVR is not started), and then the waits are KallistiOS's own. If you want the overflow counts, also call `sh4der_pvrx_ta_errors_hook(1);` here. The counts are off unless you ask for them.
2. **End every scene with `sh4der_pvrx_scene_finish()`.** That covers the screen's scene and each render target's scene. Use it in place of `pvr_scene_finish()`. This layer does not count a scene that ends with the plain call. (An optional link-time wrap, under Variants, counts those scenes too.)
3. **Wait with `sh4der_pvrx_wait_idle()`** wherever the code now calls `pvr_wait_ready(); pvr_wait_render_done();`. It returns 0 when the wait is done, and -1 when a wait failed. Call it every frame, before a texture or a tile table is rewritten, before a render target is read, and before a shutdown. It returns at once when nothing is rendering.
4. **Read a render target back.** Do this after its wait in step 3. Size the buffer with `sh4der_pvrx_dma_round(bytes)`, then call

       sh4der_pvrx_vram_download(dst, target, bytes, SH4DER_PVRX_AREA_64, SH4DER_PVRX_END_POLL, SH4DER_PVRX_DMA_US);

   `dst` must be 32-byte aligned RAM, and `bytes` must be a multiple of 32. The call returns 0 when the copy is done, and -1 when it is refused or times out. A copy that times out is stopped.
   To do other work while the copy runs, call `sh4der_pvrx_vram_download_start(dst, target, bytes, area)`, do your work, call `sh4der_pvrx_vram_download_busy()` now and then (reading it often slows the copy), and then call `sh4der_pvrx_vram_download_end()`. Do not read `dst` until the copy has ended.

   **Write a texture into video memory** the same way, the other direction:

       sh4der_pvrx_vram_upload(texture, src, bytes, SH4DER_PVRX_AREA_64, SH4DER_PVRX_DMA_US);

   `src` must be 32-byte aligned RAM and `bytes` a multiple of 32. The call writes the data cache over `src` back first, waits for the copy's interrupt, and returns 0 when the texture is in video memory or -1 when it was refused or timed out. To keep drawing while it runs, call `sh4der_pvrx_vram_upload_start(texture, src, bytes, area)`, check `sh4der_pvrx_vram_upload_busy()` once a frame, and call `sh4der_pvrx_vram_upload_end()` when it reads 0. Do not draw with the texture, and do not change `src`, until then.
5. **Count overflows, if you want to know them.** Read the counts before the frame's first list with `sh4der_pvrx_ta_errors(&a);`. Read them again after the frame's render-done wait with `sh4der_pvrx_ta_errors(&b);`. Then call `sh4der_pvrx_ta_since(&b, &a, &d);`, and `sh4der_pvrx_ta_overflow(&d)`. That last call returns 1 when a memory ran out. A 1 means the frame lost what was sent last. To fix it, send less, or give `pvr_init` a larger vertex buffer or bins. The vertex buffer is the memory that holds the polygon data the TA works from (the layer's header ties the parameter overflows to it). The bins are the object pointer blocks, the memory where the TA sorts each polygon into the list of every tile it touches. The layer's header calls them the bin pool.
6. **Change the user clip inside an open list.** The user clip is a rectangle on the screen. A polygon marked "inside" is drawn only inside it, and a polygon marked "outside" only outside it. At load, compile one untextured polygon header for the list with `pvr_poly_compile`, and keep it as `dummy_hdr`. Inside the list, send your own vertices first. Then call

       sh4der_pvrx_clip_set(&dummy_hdr, tx0, ty0, tx1, ty1);

   The rectangle is in tiles of 32 pixels, and both ends are counted. `sh4der_pvrx_clip_tiles(x0, y0, x1, y1, tile)` turns a pixel rectangle into tiles, and returns 0 for an empty one. When the call returns 1, send the polygons whose headers have `PVR_USERCLIP_INSIDE` or `PVR_USERCLIP_OUTSIDE`. A return of 0 means nothing was sent, and the old clip stays.
7. **At exit,** call `sh4der_pvrx_wait_idle();` so that nothing is rendering. Then call `sh4der_pvrx_ta_errors_hook(0);` if you turned the counts on. Then call `sh4der_pvrx_wait_hook(0);`, and then `pvr_shutdown()`.

You can read the revision before the PVR starts. The call `sh4der_pvrx_revision(&rev, &sb);` reads two registers. The one named REVISION alone says only 1.5 or 2.x, so both are read. `sh4der_pvrx_revision_name(rev, sb)` then returns the name from Sega's table (*System Architecture*, page 402, Table 9-1): "1.5", "2.2", "2.3", "2.4 or 2.41", "2.42", or "unknown".

## Variants

**The waits, hook on and off.** Find the wait you use in this table. Only `sh4der_pvrx_wait_ready_poll` keeps checking the clock while it waits, with the hook on or off.

| Call | Hook on | Hook off |
|---|---|---|
| `sh4der_pvrx_wait_idle()` | `pvr_wait_ready()`, then the render-done wait that the hook wakes, then KallistiOS's `pvr_wait_render_done()` as a backstop | KallistiOS's two waits as they are |
| `sh4der_pvrx_wait_render_done_poll(timeout_us)` | KallistiOS's `pvr_wait_render_done()`, which the hook wakes at once. `timeout_us` is not used | KallistiOS's `pvr_wait_render_done()` |
| `sh4der_pvrx_wait_ready_poll(timeout_us)` | Loops on `pvr_check_ready()` until the PVR takes a new scene, or the timeout passes. Returns -1 on a timeout, and counts it (`sh4der_pvrx_wait_timeouts()`) | The same |

Only `sh4der_pvrx_wait_ready_poll` spins against its timeout. It uses processor time for as long as it waits, and it stops at the timeout. `sh4der_pvrx_wait_render_done_poll` takes `timeout_us`, but does not use it. For the frame's wait, use `sh4der_pvrx_wait_idle()`.

**Download: which area and which end.** `SH4DER_PVRX_AREA_64` (0) reads through the 64-bit area, which is what textures and render targets use. `SH4DER_PVRX_AREA_32` (1) reads through the 32-bit area. `SH4DER_PVRX_END_POLL` (0) watches the busy bit (a flag the hardware sets while the copy runs) to see when the copy ends. `SH4DER_PVRX_END_IRQ` (1) waits for the chip's DMA-end interrupt instead.

**The optional link-time wrap.** Add `src/sh4der_pvrx_wrap.c` to the program, and pass `-Wl,--wrap=pvr_scene_finish` to the linker. Use both or neither. The file without the flag, or the flag without the file, does not link, so it never works halfway. With both in place, every plain `pvr_scene_finish` in the program, including one inside another library, is counted as if it had gone through `sh4der_pvrx_scene_finish`. The wrap counts a scene only while `sh4der_pvrx_wait_hook(1)` is on. `sh4der_pvrx_wrapped()` returns 1 once the wrap has counted a scene.

**The clip's dummy triangle.** `sh4der_pvrx_clip_set` sends a small triangle first, just off the left edge of the screen, so it draws nothing. It is there because a change of user clip takes effect one polygon too early, on every revision of the chip. The dummy polygon takes that early change in place of your last real polygon. The function checks that the dummy header was compiled. It refuses, and sends nothing, when the rectangle is turned round or leaves the screen. On a 640 x 480 screen there are 20 by 15 tiles.

## Settings

| Name | Value | What it does |
|---|---|---|
| `SH4DER_PVRX_WAIT_US` | `100000u` | The timeout of `sh4der_pvrx_wait_ready_poll`. `sh4der_pvrx_wait_idle` and `sh4der_pvrx_wait_render_done_poll` do not read it |
| `SH4DER_PVRX_DMA_US` | `200000u` | How long a download waits before it gives up. Pass it as the `timeout_us` of `sh4der_pvrx_vram_download` |
| `SH4DER_PVRX_DMA_UNIT` | `32u` | The PVR's DMA copy moves whole 32-byte units. It sets the alignment of `dst` and the step of `bytes` |
| `SH4DER_PVRX_AREA_64` / `_32` | `0` / `1` | Which video memory area a download reads through |
| `SH4DER_PVRX_END_POLL` / `_IRQ` | `0` / `1` | How a download's end is seen: the busy bit, or the interrupt |
| `SH4DER_PVRX_CMD_USERCLIP` | `0x20000000u` | The user clip command word, which `sh4der_pvrx_clip_cmd` writes |
| `SH4DER_PVRX_TA_EVENTS` | `6` | The number of error events counted, in this order: ISP (the stage of the PVR that decides which polygon is visible at each pixel), strip (a halt on a strip buffer error), PARAM (the memory where the tile accelerator keeps its parameters, the vertex buffer), OPB (the object pointer blocks, the bins), input error (a bad vertex input) and input overflow (the input queue ran over). ISP, PARAM, OPB and input overflow are the out-of-room events that the overflow flag reads |

## Pitfalls

- **Turn the hook on after `pvr_init`, and off before `pvr_shutdown`.** Turning it on waits for any render still in flight before it starts. Call it again after every later `pvr_init`, as the header asks.
- **Do not turn the hook on from inside a library pass or layer.** A library that waits calls `sh4der_pvrx_wait_idle()`, and says in its header that the client must end its own scenes through `sh4der_pvrx_scene_finish`. The client turns the hook on.
- **End every scene through `sh4der_pvrx_scene_finish`** (or the wrap). A plain `pvr_scene_finish` is not counted by this layer.
- **Wait for the render before you read or rewrite memory the PVR uses.** That memory is a texture, a render target or a tile table (the table the PVR reads to find each screen tile's list). `sh4der_pvrx_wait_idle()` does the wait. A shutdown needs it too.
- **A download needs 32-byte aligned RAM and a whole number of 32-byte units.** Round the buffer with `sh4der_pvrx_dma_round`. The PVR must not be rendering into the video memory you read.
- **Do not read `dst` while a copy runs.** Reading the busy bit often slows the copy down.
- **Uploads and downloads share one channel.** A start is refused while a copy runs either way, so one part of the program should own the queue of copies.
- **The upload has not run on a console yet.** Check its speed (bytes a millisecond) and that every byte arrives before you rely on it; the address range register (SB_PDAPRO) holds the value tested for the download.
- **KallistiOS only logs the error events, and only in its debug build.** When a buffer overflows, KallistiOS does not discard anything, and it sets no flag. The counts in this layer are the only record. An overflow loses the last thing sent in that frame.
- **The error counts are opt-in, and go on after `pvr_init`.** Turn them off again before shutdown.
- **A render target is at most 480 rows.** A target does not render past row 479. The rule the header gives is to render two rows taller than the map you need. The last 32 bytes of a render arrive one render late. This repository does not say why that happens, so the cause is not known here.
- **The clip change is one polygon early.** Send your own vertices before `sh4der_pvrx_clip_set`, not after it. The dummy header must be compiled first, and the rectangle must lie on the screen in whole tiles.
- **It needs a current KallistiOS.** The header says which KallistiOS revision the layer was written against. Check the calls against your own KallistiOS before you rely on them.

## Related

- [Tile-Cut Render Pass](tilecut.md): cuts a render target's pass to its own size, so a small target is not drawn through the whole screen's tile list.
- [Shadow Maps: Drawn by the PVR](psm-route-a.md): a render target pass that waits for the PVR every frame.
- [Timed run for a live program [waitrun]](waitrun.md): a run that records frame times and shuts the PVR down at its end.
- [Tools and safety](../start-here/genre-tools-and-safety.md): the guide that puts this layer with the other tools.

Header: [include/sh4der_pvrx.h](../../include/sh4der_pvrx.h). Build: [src/sh4der_pvrx.c](../../src/sh4der_pvrx.c) (Dreamcast only), and the optional wrap [src/sh4der_pvrx_wrap.c](../../src/sh4der_pvrx_wrap.c). Tests: [test/pvrx_test.c](../../test/pvrx_test.c) checks the inline part (the alignment, the addresses, the counters, the clip words and the revision table) on a host. The waits, the download and the clip run only on a Dreamcast.
