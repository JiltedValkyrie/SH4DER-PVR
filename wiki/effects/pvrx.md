---
title: "PVR extras [pvrx]: the woken wait, a video memory copy, error counts and a clip"
tags: [effect, pvrx, pvr, wait, dma, clip, tools]
updated: 2026-12-06
sources: [include/sh4der_pvrx.h, src/sh4der_pvrx.c, src/sh4der_pvrx_wrap.c, test/pvrx_test.c, AGENTS.md (Call order: pvrx, Waiting for the PVR)]
---
# PVR extras [pvrx]: the woken wait, a video memory copy, error counts and a clip

**What you will learn:** what this layer adds on top of KallistiOS's PVR driver, which calls to make and in what order, and what each setting does.
**For:** a programmer whose program waits for the PVR every frame, reads a render target back, or wants to know that a frame ran the tile accelerator out of room.

> **In plain words.** The PowerVR chip (the PVR) draws the picture in the background. Before the program reuses the memory the picture lives in, it has to wait until the chip says "done". KallistiOS's wait for that goes to sleep, and the scheduler wakes it only on its next tick, so a frame can lose up to a tick after the picture is already finished. This layer adds a handler to the "picture done" interrupt that also tells the scheduler to run the sleeping program at once. It also adds four things: a copy of video memory into ordinary RAM by the chip's own DMA (direct memory access, a copy the chip does without the CPU), counters for when the tile accelerator (the part that takes the triangles) ran out of room, a read of which Holly (the PVR chip) revision the console has, and a safe way to change the screen clip. It is a layer: it calls KallistiOS and edits none of its files.

## What it looks like

Nothing shows on the screen. The effect is in the frame time: a program that waits for a render target every frame gets its time back, and the other calls give numbers a program can read or act on.

| Part | Calls | What it gives you |
|---|---|---|
| The woken wait | `sh4der_pvrx_wait_hook`, `sh4der_pvrx_wait_idle`, `sh4der_pvrx_wait_render_done_poll`, `sh4der_pvrx_wait_ready_poll`, `sh4der_pvrx_scene_finish` | The program sleeps and is woken the moment the picture is done |
| Download | `sh4der_pvrx_vram_download` and its `_start`, `_busy`, `_end` parts | A copy of video memory into RAM, by the PVR's DMA |
| Error counts | `sh4der_pvrx_ta_errors_hook`, `sh4der_pvrx_ta_errors`, `sh4der_pvrx_ta_since`, `sh4der_pvrx_ta_overflow` | Counts of the six tile accelerator error events, and a flag when memory ran out |
| Revision | `sh4der_pvrx_revision`, `sh4der_pvrx_revision_name` | Holly's revision, read from two registers |
| Clip | `sh4der_pvrx_clip_set`, `sh4der_pvrx_clip_tiles` | A change of the user clip inside an open list |

## How to add it

The waits are the first thing to get right. The rule is one line: the wait is KallistiOS's own sleeping wait, woken at once by the hook. Nothing in this layer spins on a clock to see whether the picture is done.

1. **After every `pvr_init`** (and after any later `pvr_init`), call `sh4der_pvrx_wait_hook(1);`. Any non-zero value turns it on. It returns 1 when the hook is live and 0 when there was no handler to chain (the PVR is not started), in which case the waits are KallistiOS's. If you want the overflow counts, also call `sh4der_pvrx_ta_errors_hook(1);` here (it is opt-in).
2. **End every scene through `sh4der_pvrx_scene_finish()`**: the screen's scene and each render target's. Use it in place of `pvr_scene_finish()`. A scene ended with the plain call is not counted by this layer. (An optional link-time wrap is in Variants.)
3. **Wait with `sh4der_pvrx_wait_idle()`** where the code now calls `pvr_wait_ready(); pvr_wait_render_done();`. It returns 0 when done and -1 when a wait failed. Use it every frame, before a texture or tile table is rewritten, before a render target is read, and before a shutdown. It returns at once when nothing is rendering.
4. **Read a render target back** (after its wait from step 3): size the buffer with `sh4der_pvrx_dma_round(bytes)`, then call
   `sh4der_pvrx_vram_download(dst, target, bytes, SH4DER_PVRX_AREA_64, SH4DER_PVRX_END_POLL, SH4DER_PVRX_DMA_US);`
   `dst` must be 32-byte aligned RAM and `bytes` a multiple of 32. It returns 0 when copied and -1 when refused or timed out (the copy is then stopped).
   To do other work while the copy runs: `sh4der_pvrx_vram_download_start(dst, target, bytes, area)`, your work, `sh4der_pvrx_vram_download_busy()` now and then (reading it often slows the copy), then `sh4der_pvrx_vram_download_end()`. Do not read `dst` until the copy has ended.
5. **Count overflows, if you want to know them.** Read the counts before the frame's first list with `sh4der_pvrx_ta_errors(&a);`, and again after the frame's render-done wait with `sh4der_pvrx_ta_errors(&b);`. Then `sh4der_pvrx_ta_since(&b, &a, &d);` and `sh4der_pvrx_ta_overflow(&d)`, which returns 1 when a memory ran out. A 1 means the frame lost what was sent last: send less, or give `pvr_init` a larger vertex buffer or larger bins.
6. **Change the user clip inside an open list.** At load, compile one untextured polygon header for the list (`pvr_poly_compile`) and keep it as `dummy_hdr`. In the list, send your own vertices first, then call
   `sh4der_pvrx_clip_set(&dummy_hdr, tx0, ty0, tx1, ty1);`
   The rectangle is in tiles of 32 pixels, both ends counted. `sh4der_pvrx_clip_tiles(x0, y0, x1, y1, tile)` turns a pixel rectangle into tiles (it returns 0 for an empty one). After the call returns 1, send the polygons whose headers have `PVR_USERCLIP_INSIDE` or `PVR_USERCLIP_OUTSIDE`. A return of 0 means nothing was sent and the old clip stays.
7. **At exit**, call `sh4der_pvrx_wait_idle();` so nothing is rendering, then `sh4der_pvrx_ta_errors_hook(0);` if you turned it on, then `sh4der_pvrx_wait_hook(0);`, then `pvr_shutdown()`.

Reading the revision needs no PVR start: `sh4der_pvrx_revision(&rev, &sb);` reads the two registers, and `sh4der_pvrx_revision_name(rev, sb)` returns the name from Sega's table: "1.5", "2.2", "2.3", "2.4 or 2.41", "2.42" or "unknown". REVISION alone says only 1.5 or 2.x, which is why both values are read.

## Variants

**The two waits, hook on and off.** Read the `_poll` names from this table. With the hook on, only `sh4der_pvrx_wait_ready_poll` spins on a clock.

| Call | Hook on | Hook off |
|---|---|---|
| `sh4der_pvrx_wait_idle()` | `pvr_wait_ready()`, then the woken render-done wait, then KallistiOS's `pvr_wait_render_done()` as a backstop | KallistiOS's two waits as they are |
| `sh4der_pvrx_wait_render_done_poll(timeout_us)` | KallistiOS's `pvr_wait_render_done()`, woken at once by the hook. `timeout_us` is not used | KallistiOS's `pvr_wait_render_done()` |
| `sh4der_pvrx_wait_ready_poll(timeout_us)` | Spins on `pvr_check_ready()` until the PVR takes a new scene, or the timeout passes. Returns -1 on a timeout and counts it (`sh4der_pvrx_wait_timeouts()`) | The same |

Only `sh4der_pvrx_wait_ready_poll` spins against its timeout; `sh4der_pvrx_wait_render_done_poll` takes `timeout_us` and does not use it. Use `sh4der_pvrx_wait_idle()` for the frame's wait; use the ready poll only where a bounded wait matters more than the frame's time.

**Download: which area and which end.** `SH4DER_PVRX_AREA_64` (0) reads through the 64-bit area, which is what textures and render targets use. `SH4DER_PVRX_AREA_32` (1) reads through the 32-bit area. `SH4DER_PVRX_END_POLL` (0) reads the busy bit to see the end. `SH4DER_PVRX_END_IRQ` (1) waits for the chip's DMA-end interrupt instead.

**The optional link-time wrap.** Add `src/sh4der_pvrx_wrap.c` to the program and pass `-Wl,--wrap=pvr_scene_finish` to the linker, both or neither. Then every plain `pvr_scene_finish` in the program, including one in another library, is counted as if it had gone through `sh4der_pvrx_scene_finish`. Use both or neither: the file without the flag, or the flag without the file, does not link, so it never half works. `sh4der_pvrx_wrapped()` returns 1 once the wrap has counted a scene.

**The clip's dummy triangle.** `sh4der_pvrx_clip_set` sends a small triangle first, off the left edge of the screen, so it draws nothing. It exists because a change of user clip takes effect one polygon too soon, on every revision of the chip: the dummy polygon takes the early change in place of your last polygon. The function checks that the dummy header was compiled, and it refuses (sends nothing) when the rectangle is turned round or leaves the screen. On a 640 x 480 screen there are 20 by 15 tiles.

## Settings

| Name | Value | What it does |
|---|---|---|
| `SH4DER_PVRX_WAIT_US` | `100000u` | The timeout of `sh4der_pvrx_wait_ready_poll`. The woken waits do not read it |
| `SH4DER_PVRX_DMA_US` | `200000u` | How long a download waits before it gives up. Pass it as the `timeout_us` of `sh4der_pvrx_vram_download` |
| `SH4DER_PVRX_DMA_UNIT` | `32u` | PVR-DMA moves whole 32-byte units. Sets the alignment of `dst` and the step of `bytes` |
| `SH4DER_PVRX_AREA_64` / `_32` | `0` / `1` | Which video memory area a download reads through |
| `SH4DER_PVRX_END_POLL` / `_IRQ` | `0` / `1` | How a download's end is seen: the busy bit, or the interrupt |
| `SH4DER_PVRX_CMD_USERCLIP` | `0x20000000u` | The user clip command word, which `sh4der_pvrx_clip_cmd` writes |
| `SH4DER_PVRX_TA_EVENTS` | `6` | The number of error events counted. In order: ISP, strip, PARAM, OPB, input error, input overflow |

## Pitfalls

- **Turn the hook on after `pvr_init`, and off before `pvr_shutdown`.** Turning it on first waits for any render still in flight. Call it again after every later `pvr_init`, as the header asks.
- **Do not turn the hook on from inside a library pass or layer.** A library that waits calls `sh4der_pvrx_wait_idle()` and says in its header that the client must end its own scenes through `sh4der_pvrx_scene_finish`. The client turns the hook on.
- **Every scene through `sh4der_pvrx_scene_finish`** (or the wrap). A plain `pvr_scene_finish` is not counted by this layer.
- **Wait for the render before you read or rewrite memory the PVR uses.** That is a texture, a render target or a tile table. `sh4der_pvrx_wait_idle()` does it; a shutdown needs it too.
- **A download needs 32-byte aligned RAM and a whole number of 32-byte units.** Round the buffer with `sh4der_pvrx_dma_round`. The PVR must not be rendering into the video memory you read.
- **Do not read `dst` while a copy runs.** Reading the busy bit often slows the copy down.
- **KallistiOS only logs the error events, in its debug build, and drops nothing.** It sets no overflow flag. The counts here are the only record, and an overflow loses the last thing sent in that frame.
- **The error counts are opt-in and go after `pvr_init`.** Turn them off again before shutdown.
- **A render target is at most 480 rows.** A target does not render past row 479. The header's rule for a target: render two rows taller than the map you need, because the last 32 bytes of a render arrive one render late.
- **The clip change is one polygon early.** Send your own vertices before `sh4der_pvrx_clip_set`, not after it. The dummy header must be compiled, and the rectangle must lie on the screen in whole tiles.
- **Needs a current KallistiOS.** The layer was written against one KallistiOS revision (the note in its header). Check the calls against your own KallistiOS before you rely on them.

## Related

- [Tile-cut pass [tilecut]](tilecut.md): cuts a render target's pass to its own size, so a small target is not drawn through the whole screen's tile list.
- [Route A shadow pass [psm-route-a]](psm-route-a.md): a render target pass that uses the woken wait every frame.
- [Timed run for a live program [waitrun]](waitrun.md): a run that records frame times and shuts the PVR down at its end.
- [Tools and safety](../start-here/genre-tools-and-safety.md): the guide that puts this layer with the other tools.

Header: [include/sh4der_pvrx.h](../../include/sh4der_pvrx.h). Build: [src/sh4der_pvrx.c](../../src/sh4der_pvrx.c) (Dreamcast only), and the optional wrap [src/sh4der_pvrx_wrap.c](../../src/sh4der_pvrx_wrap.c). Tests: [test/pvrx_test.c](../../test/pvrx_test.c) checks the inline part (the alignment, the addresses, the counters, the clip words and the revision table) on a host; the waits, the download and the clip run only on a Dreamcast.
