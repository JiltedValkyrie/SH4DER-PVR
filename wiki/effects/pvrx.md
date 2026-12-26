---
title: "PVR Extensions"
tags: [effect, pvrx, pvr, wait, dma, clip, tools]
updated: 2026-12-08
sources: [include/sh4der_pvrx.h, src/sh4der_pvrx.c, src/sh4der_pvrx_wrap.c, src/sh4der_pvrx_wrap_begin.c, test/pvrx_test.c, tools/check_waits.py, "AGENTS.md (Call order: pvrx, Waiting for the PVR)"]
---
# PVR Extensions

**What you will learn:** what this layer adds on top of KallistiOS's PVR driver (KallistiOS is the operating system the Dreamcast programs run on), which calls to make and in what order, and what each setting does.
**For:** a programmer whose program waits for the PVR every frame, reads a render target back, or wants to know whether the tile accelerator ran out of room in a frame.

> **The one rule: never wait for ready inside a scene.** Wait between scenes: after `pvr_scene_finish`, before the next `pvr_scene_begin`. KallistiOS says the PVR is ready for a new scene only once every list that `pvr_init` gave room to has been sent, and it sends the lists a program left out only when the scene finishes. So a wait for ready inside a scene, in a program that gives room to a list it does not use every frame, runs out its whole timeout (100 ms) every frame, and nothing on screen says why. This layer's wait guard refuses that wait at once and counts it.

> **In plain words.** The PowerVR chip (the PVR) draws the picture in the background. Before the program reuses the memory the picture lives in, it has to wait until the chip says "done". KallistiOS's wait for that goes to sleep, and the scheduler (the part of KallistiOS that decides which code runs next) wakes it on its next tick. Reading KallistiOS's source, that tick delay can leave a frame waiting for up to a tick after the picture is already finished. This layer adds a handler to the "picture done" interrupt, and that handler also tells the scheduler to run the sleeping program at once. The layer also adds four things. It can copy video memory into ordinary RAM, using the PVR's DMA (direct memory access, a copy the hardware makes without the CPU doing the work). It counts six error events of the tile accelerator (the part that takes the triangles), and three of them mean it ran out of room. It reads which revision of Holly (the larger chip that holds the PowerVR2 graphics core and the logic for the system bus) the console has. And it gives a safe way to change the screen clip. It is a layer: it calls KallistiOS and edits none of its files.

## What it looks like

Nothing shows on the screen. The layer is meant to save frame time for a program that waits for a render target every frame: its wait is woken as soon as the picture is done, instead of on the next scheduler tick. The other calls give a program numbers it can read, a copy of video memory, a clip change, or a way to see which revision of the chip it is on.

| Part | Calls | What it gives you |
|---|---|---|
| The wake-up wait | `sh4der_pvrx_wait_hook`, `sh4der_pvrx_wait_idle`, `sh4der_pvrx_wait_render_done_poll`, `sh4der_pvrx_scene_finish` | The program sleeps, and the layer's handler wakes it as soon as the picture is done |
| The wait guard | `sh4der_pvrx_scene_begin`, `sh4der_pvrx_frame_check`, `sh4der_pvrx_frame_line`, `sh4der_pvrx_wait_misuse` | A wait for ready inside a scene is refused at once and counted; every wait is timed, and an overlay gets the frame's waits in one line |
| The spinning ready wait | `sh4der_pvrx_wait_ready_poll` | The program checks the clock in a loop until the PVR takes a new scene, or a timeout passes |
| Download | `sh4der_pvrx_vram_download` and its `_start`, `_busy`, `_end` parts | A copy of video memory into RAM, made by the PVR's DMA |
| Upload | `sh4der_pvrx_vram_upload` and its `_start`, `_busy`, `_end` parts | A copy of RAM into video memory (a texture) by the same DMA, while the CPU does other work |
| Error counts | `sh4der_pvrx_ta_errors_hook`, `sh4der_pvrx_ta_errors`, `sh4der_pvrx_ta_since`, `sh4der_pvrx_ta_overflow`, `sh4der_pvrx_ta_opb_switches` | Counts of the six tile accelerator error events, a flag that says when memory ran out, and the count of OPB events raised by KallistiOS's buffer switch, which the counts leave out |
| Revision | `sh4der_pvrx_revision`, `sh4der_pvrx_revision_name` | The Holly revision, read from two registers |
| Clip | `sh4der_pvrx_clip_set`, `sh4der_pvrx_clip_tiles` | A change of the user clip inside an open list |

## How to add it

Get the waits right first. The wait that ends a frame stays KallistiOS's own sleeping wait. The hook is this layer's handler on the picture-done interrupt (the signal the PVR sends when it has finished drawing). You switch it on with `sh4der_pvrx_wait_hook(1)`, and while it is on, it wakes the sleeping wait at once. Nothing here checks a clock to learn whether the picture is done. The one exception is `sh4der_pvrx_wait_ready_poll`, covered under Variants below. It loops until the PVR takes a new scene, not until the picture is finished.

1. **After every `pvr_init`** (and after any later `pvr_init`), call `sh4der_pvrx_wait_hook(1);`. Any non-zero value turns the hook on. The call returns 1 when the hook is live. It returns 0 when there was no handler to chain on (the PVR is not started), and then the waits are KallistiOS's own. If you want the overflow counts, also call `sh4der_pvrx_ta_errors_hook(1);` here. The counts are off unless you ask for them.
2. **Begin every scene with `sh4der_pvrx_scene_begin()`, and end it with `sh4der_pvrx_scene_finish()`.** That covers the screen's scene and each render target's scene. Use them in place of `pvr_scene_begin()` and `pvr_scene_finish()`. A render target's scene begins with `sh4der_pvrx_scene_begin_rtt(txr, w, h, stride)` (compile `src/sh4der_pvrx.c` with `-DSH4DER_PVRX_HAVE_RTT` on a KallistiOS that has `pvr_scene_begin_rtt`), or with your own begin followed by `sh4der_pvrx_scene_begun()`. This layer does not see a scene that begins or ends with the plain calls. (Two optional link-time wraps, under Variants, make it see those too.)
3. **Wait with `sh4der_pvrx_wait_idle()`, between scenes,** wherever the code now calls `pvr_wait_ready(); pvr_wait_render_done();`. It returns 0 when the wait is done, and -1 when a wait failed. Call it every frame, before a texture or a tile table is rewritten, before a render target is read, and before a shutdown. It returns at once when nothing is rendering. Inside an open scene it refuses: it returns `SH4DER_PVRX_WAIT_MISUSE` (-2) at once, without waiting, and counts it. A program built without `NDEBUG` also stops there, with a message on the debug log that names the wait.
4. **Show the waits on an overlay, if you have one.** Once per frame, between scenes, call `sh4der_pvrx_frame_check(&f)` with a `sh4der_pvrx_frame_t f`. It needs no setup. It returns 1 when the frame had a refused wait, a wait that timed out, a wait longer than one frame, or a scene that ended where the layer could not see it. `sh4der_pvrx_frame_line(&f, line)` writes one line of it into a `char line[SH4DER_PVRX_LINE]`: "waits ok 0.4 of 16.7 ms" on a good frame (the time spent waiting, then the frame time), and "waits: 1 in a scene 0 timed out 1 slow" on a bad one.
5. **Copy between video memory and RAM.**

   > **NEVER USE DURING A DISC READ.** PVR-DMA shares DMAC channel 0 (DDT mode) with GD-ROM G1 DMA (`BUS-060`, `BUS-074`), so concurrent reads can hang the drive. Use PVR-DMA only for **lazy hot-swaps when VRAM is low** and you need to emergency-swap an asset out/in without using the SH-4, through the DMA queue ([`dmaq.md`](dmaq.md)). For normal loads and uploads between scenes, use CPU `pvr_txr_load`. For runtime copies in games with disc loads or streaming audio, use the direct **DMAC channel 3 route** instead ([SH-4 DMAC channels 1 and 3](../hardware/ledger-bus-dma.md#sh-4-dmac-channels-1-and-3-ram-to-ram), [`demo/dmach/dmach_spike.c`](../../demo/dmach/dmach_spike.c), `BUS-065`/`BUS-067`).

   To read a render target back, first wait for it
   as in step 3. Size the buffer with `sh4der_pvrx_dma_round(bytes)`, then call

       sh4der_pvrx_vram_download(dst, target, bytes, SH4DER_PVRX_AREA_64, SH4DER_PVRX_END_POLL, SH4DER_PVRX_DMA_US);

   `dst` must be 32-byte aligned RAM, and `bytes` must be a multiple of 32. The call returns 0 when the copy is done, and -1 when it is refused or times out. A copy that times out is told to stop, but the hardware cannot be relied on to halt it at once, so do not reuse the buffer or that video memory straight after a timeout.
   To do other work while the copy runs, call `sh4der_pvrx_vram_download_start(dst, target, bytes, area)`, do your work, call `sh4der_pvrx_vram_download_busy()` now and then (reading it often slows the copy), and then call `sh4der_pvrx_vram_download_end()`. Do not read `dst` until the copy has ended.

   **Write a texture into video memory** the same way, the other direction:

       sh4der_pvrx_vram_upload(texture, src, bytes, SH4DER_PVRX_AREA_64, SH4DER_PVRX_DMA_US);

   `src` must be 32-byte aligned RAM and `bytes` a multiple of 32. The call writes the data cache over `src` back first, waits for the copy's interrupt, and returns 0 when the texture is in video memory or -1 when it was refused or timed out. To keep drawing while it runs, call `sh4der_pvrx_vram_upload_start(texture, src, bytes, area)`, check `sh4der_pvrx_vram_upload_busy()` once a frame, and call `sh4der_pvrx_vram_upload_end()` when it reads 0. Do not draw with the texture, and do not change `src`, until then.

   To rewrite a texture that is drawn every frame, call `sh4der_pvrx_txr_upload(texture, src, bytes)` instead. It first waits for the last finished scene to finish drawing, because that scene may still read the texture, and then makes the same copy through the 64-bit area. It returns 0 when the copy ended and -1 when it was refused: a source that is not 32-byte aligned, a wait that failed, or a transfer queue that holds the channel. The glow, shafts and focus effects use it. `sh4der_pvrx_txr_counts(&copied, &refused)` gives how many of these copies ended and how many were refused since start-up, so a program can check that nothing was refused.
6. **Count overflows, if you want to know them.** Read the counts before the frame's first list with `sh4der_pvrx_ta_errors(&a);`. Read them again after the frame's render-done wait with `sh4der_pvrx_ta_errors(&b);`. Then call `sh4der_pvrx_ta_since(&b, &a, &d);`, and `sh4der_pvrx_ta_overflow(&d)`. That last call returns 1 when the vertex buffer, the bins or the input queue ran out. A 1 means the frame lost what was sent last. To fix it, send less, or give `pvr_init` a larger vertex buffer or bins. Read the counts themselves when the flag is set: the pitfalls below say which kind can be raised with nothing lost. The vertex buffer is the memory that holds the polygon data the TA works from (the layer's header ties the parameter overflows to it). The bins are the object pointer blocks, the memory where the TA sorts each polygon into the list of every tile it touches. The layer's header calls them the bin pool.
7. **Change the user clip inside an open list.** The user clip is a rectangle on the screen. A polygon marked "inside" is drawn only inside it, and a polygon marked "outside" only outside it. At load, compile one untextured polygon header for the list with `pvr_poly_compile`, and keep it as `dummy_hdr`. Inside the list, send your own vertices first. Then call

       sh4der_pvrx_clip_set(&dummy_hdr, tx0, ty0, tx1, ty1);

   The rectangle is in tiles of 32 pixels, and both ends are counted. `sh4der_pvrx_clip_tiles(x0, y0, x1, y1, tile)` turns a pixel rectangle into tiles, and returns 0 for an empty one. When the call returns 1, send the polygons whose headers have `PVR_USERCLIP_INSIDE` or `PVR_USERCLIP_OUTSIDE`. A return of 0 means nothing was sent, and the old clip stays.
8. **At exit,** call `sh4der_pvrx_wait_idle();` so that nothing is rendering. Then call `sh4der_pvrx_ta_errors_hook(0);` if you turned the counts on. Then call `sh4der_pvrx_wait_hook(0);`, and then `pvr_shutdown()`.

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

**The optional begin wrap.** Add `src/sh4der_pvrx_wrap_begin.c` to the program, and pass `-Wl,--wrap=pvr_scene_begin,--wrap=pvr_scene_begin_txr` to the linker (and `--wrap=pvr_scene_begin_rtt`, with the file compiled with `-DSH4DER_PVRX_HAVE_RTT`, on a KallistiOS that has it). Use both or neither, as with the finish wrap. Every plain scene begin in the program is then seen by the wait guard. Link the finish wrap with it, or end every scene through `sh4der_pvrx_scene_finish`: the guard must see each scene end too. `sh4der_pvrx_begin_wrapped()` returns 1 once the wrap has seen a scene begin.

**The clip's dummy triangle.** `sh4der_pvrx_clip_set` sends a small triangle first, just off the left edge of the screen, so it draws nothing. It is there because a change of user clip takes effect one polygon too early, on every revision of the chip. The dummy polygon takes that early change in place of your last real polygon. A debug build (one without `NDEBUG`) checks that the dummy header was compiled and stops with an assert if it was not. The function refuses, and sends nothing, when the rectangle is turned round or leaves the screen. On a 640 x 480 screen there are 20 by 15 tiles.

## Settings

| Name | Value | What it does |
|---|---|---|
| `SH4DER_PVRX_WAIT_US` | `100000u` | The timeout of `sh4der_pvrx_wait_ready_poll`. `sh4der_pvrx_wait_idle` and `sh4der_pvrx_wait_render_done_poll` do not read it |
| `SH4DER_PVRX_WAIT_SLOW_US` | `16667u` | A wait through this layer longer than this many microseconds (one frame at 60 Hz) is counted as slow |
| `SH4DER_PVRX_WAIT_MISUSE` | `-2` | What `sh4der_pvrx_wait_idle` and `sh4der_pvrx_wait_ready_poll` return, at once, inside an open scene |
| `SH4DER_PVRX_LINE` | `48u` | The size of the buffer `sh4der_pvrx_frame_line` fills, its closing 0 included |
| `SH4DER_PVRX_STRICT` | `1` without `NDEBUG`, `0` with it | 1: a wait for ready inside a scene, or a scene that ended where the layer could not see it, writes a message on the debug log and stops the program. Read when `src/sh4der_pvrx.c` is compiled |
| `SH4DER_PVRX_DMA_US` | `200000u` | How long a download or an upload waits before it gives up. Pass it as the `timeout_us` of `sh4der_pvrx_vram_download` |
| `SH4DER_PVRX_DMA_UNIT` | `32u` | The PVR's DMA copy moves whole 32-byte units. It sets the alignment of `dst` and the step of `bytes` |
| `SH4DER_PVRX_AREA_64` / `_32` | `0` / `1` | Which video memory area a download reads, or an upload writes, through |
| `SH4DER_PVRX_END_POLL` / `_IRQ` | `0` / `1` | How a download's end is seen: the busy bit, or the interrupt. An upload always ends by the interrupt |
| `SH4DER_PVRX_CMD_USERCLIP` | `0x20000000u` | The user clip command word, which `sh4der_pvrx_clip_cmd` writes |
| `SH4DER_PVRX_OPB_POS_SHIFT` | `2u` | The tile accelerator's next-block register counts 4-byte words; shifted left by this, it is a byte address to compare with the spare area's start |
| `SH4DER_PVRX_TA_EVENTS` | `6` | The number of error events counted, in this order: ISP (a render filled the parameter cache of the ISP, the stage that decides which polygon is visible at each pixel; this is its sort cache, not the vertex buffer), strip (a render stopped because the strip buffer was switched), PARAM (the tile accelerator's parameters filled the vertex buffer), OPB (the object pointer blocks, the bins, filled up), input error (a strip of one or two vertices, or a record cut short) and input overflow (the input queue ran over). PARAM, OPB and input overflow are the out-of-room events that the overflow flag reads |

## Pitfalls

- **Turn the hook on after `pvr_init`, and off before `pvr_shutdown`.** Turning it on waits for any render still in flight before it starts. Call it again after every later `pvr_init`, as the header asks.
- **Do not turn the hook on from inside a library pass or layer.** A library that waits calls `sh4der_pvrx_wait_idle()`, and says in its header that the client must end its own scenes through `sh4der_pvrx_scene_finish`. The client turns the hook on.
- **End every scene through `sh4der_pvrx_scene_finish`** (or the wrap). A plain `pvr_scene_finish` is not counted by this layer.
- **Never wait for ready inside a scene.** A wait for render done inside a scene is fine: it waits for the scene before. A wait for ready (`sh4der_pvrx_wait_idle`, `sh4der_pvrx_wait_ready_poll`, KallistiOS's `pvr_wait_ready`) belongs between scenes. The guard catches it only in scenes it saw begin. `tools/check_waits.py`, which `make test` runs, finds one written between a begin and a finish in the same function in `src/` or `demo/`, and fails on any new direct call of KallistiOS's waits or finish.
- **A scene the guard saw begin must end where it can see it.** If it ends with a plain `pvr_scene_finish` and no finish wrap, the next begin finds it still open. The guard counts that, stops refusing waits for the rest of the run (it can no longer tell where a scene ends), shows "waits: a scene ended unseen" on the overlay line and, with `SH4DER_PVRX_STRICT` 1, stops the program with a message. A program that begins no scene through this layer sees no change at all.
- **Wait for the render before you read or rewrite memory the PVR uses.** That memory is a texture, a render target or a tile table (the table the PVR reads to find each screen tile's list). `sh4der_pvrx_wait_idle()` does the wait. A shutdown needs it too.
- **A download needs 32-byte aligned RAM and a whole number of 32-byte units.** Round the buffer with `sh4der_pvrx_dma_round`. The PVR must not be rendering into the video memory you read.
- **Do not read `dst` while a copy runs.** Reading the busy bit often slows the copy down.
- **Do not run PVR-DMA beside GD-ROM reads.** Because PVR-DMA and GD-ROM G1 DMA share DMAC channel 0 in DDT mode (`BUS-060`, `BUS-074`), disc reads are fragile when PVR-DMA is active. Use the direct [DMAC channel 3 route](../hardware/ledger-bus-dma.md#sh-4-dmac-channels-1-and-3-ram-to-ram) ([`demo/dmach/dmach_spike.c`](../../demo/dmach/dmach_spike.c)) instead for runtime copies; only use PVR-DMA when you know for a fact there will be no GD-ROM reads.
- **Uploads and downloads share one channel.** A start is refused while a copy runs either way, so one part of the program should own the queue of copies. In a game that copies while it draws, that owner is the [PVR DMA Transfer Queue](dmaq.md): it starts copies only between a scene's finish and the next begin, and while it is on, `sh4der_pvrx_vram_download` and `sh4der_pvrx_vram_upload` refuse with -1.
- **Check an upload's bytes and speed before you rely on it.** Measure its speed in bytes a millisecond and confirm that every byte arrives. The address range register (SB_PDAPRO) holds the value tested for the download.
- **KallistiOS only logs the error events, and only in its debug build.** When a buffer overflows, KallistiOS does not discard anything, and it sets no flag. The counts in this layer are the only record. An overflow loses the last thing sent in that frame.
- **The error counts are opt-in, and go on after `pvr_init`.** Turn them off again before shutdown.
- **Not every error event means something was lost.** The ISP event is raised when a render fills the sort cache, and the render goes on with every pixel right, so the overflow flag leaves it out.
- **The OPB event has two causes, and the counts keep only the real one.** A real one loses the last polygons in the busiest tiles. The other comes from KallistiOS switching the tile accelerator to its other buffer set when a render starts: it writes the new set's object-buffer limits and restarts the tile accelerator, and the event is raised with nothing lost. With KallistiOS's spare tile bins (`opb_overflow_count` 3, as in `pvr_default_params`) that happens once every two frames, on the switch back to the first set. With no spare bins (`opb_overflow_count` 0) it happens on every switch. The handler reads four tile accelerator registers at each OPB event: when no spare block and no vertex of the new set has been taken yet, the event is a switch, and it goes to `sh4der_pvrx_ta_opb_switches()` instead of the counts.
- **One real overflow can still be read as a switch.** KallistiOS handles a list's done event before the error events in the same interrupt. A real overflow in a frame's last list whose event arrives in the same interrupt as that list's done event is read after the switch, and is counted in `sh4der_pvrx_ta_opb_switches()`. So an OPB count of 0 does not by itself prove that nothing was lost: check the picture as well. A real overflow drops polygons you can see; a test can compare its screenshots byte for byte with known good ones. If the switch count grows faster than once every two frames with the default spare bins, look for that.
- **Leave spare tile bins on.** A program that fills `pvr_init_params_t` itself, for example with a designated initializer, gets `opb_overflow_count` 0 unless it sets it: no spare bins at all, so any tile whose list outgrows its first block loses polygons. Set it to 3, as `pvr_default_params` does, unless you have measured that fewer will do.
- **A render target is at most 480 rows.** A target does not render past row 479. The rule the header gives is to render two rows taller than the map you need. The last 32 bytes of a render arrive one render late. This repository does not say why that happens, so the cause is not known here.
- **The clip change is one polygon early.** Send your own vertices before `sh4der_pvrx_clip_set`, not after it. The dummy header must be compiled first, and the rectangle must lie on the screen in whole tiles.
- **It needs a current KallistiOS.** The header says which KallistiOS revision the layer was written against. Check the calls against your own KallistiOS before you rely on them.

## Related

- [SH-4 DMAC channels 1 and 3](../hardware/ledger-bus-dma.md#sh-4-dmac-channels-1-and-3-ram-to-ram): the recommended direct DMAC CH3 copy route ([`demo/dmach/dmach_spike.c`](../../demo/dmach/dmach_spike.c)) when GD-ROM reads may occur.
- [Tile-Cut Render Pass](tilecut.md): cuts a render target's pass to its own size, so a small target is not drawn through the whole screen's tile list.
- [Shadow Maps: Drawn by the PVR](psm-route-a.md): a render target pass that waits for the PVR every frame.
- [Timed run for a live program [waitrun]](waitrun.md): a run that records frame times and shuts the PVR down at its end.
- [Tools and safety](../start-here/genre-tools-and-safety.md): the guide that puts this layer with the other tools.

Header: [include/sh4der_pvrx.h](../../include/sh4der_pvrx.h). Build: [src/sh4der_pvrx.c](../../src/sh4der_pvrx.c) (Dreamcast only), and the optional wraps [src/sh4der_pvrx_wrap.c](../../src/sh4der_pvrx_wrap.c) and [src/sh4der_pvrx_wrap_begin.c](../../src/sh4der_pvrx_wrap_begin.c). Tests: [test/pvrx_test.c](../../test/pvrx_test.c) checks the inline part (the alignment, the addresses, the counters, the clip words, the revision table, and the wait guard with a made-up clock) on a host. The waits, the download and the clip run only on a Dreamcast.
