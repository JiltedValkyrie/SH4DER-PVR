---
title: "PVR DMA Transfer Queue"
tags: [effect, dmaq, pvrx, pvr, dma, texture, streaming, tools]
updated: 2026-12-13
sources: [include/sh4der_dmaq.h, src/sh4der_dmaq.c, include/sh4der_pvrx.h, src/sh4der_pvrx.c, test/dmaq_test.c, demo/dmaq/dmaq_spike.c]
---
# PVR DMA Transfer Queue

**What you will learn:** how to move textures between RAM and video memory while a game runs, through one queue that owns a DMA channel, which channel to pick, and which calls to make in what order.
**For:** a programmer whose game swaps graphics in and out of video memory as it plays: weapon textures on a weapon change, HUD pictures, streamed art.

> **In plain words.** DMA (direct memory access) is a copier that moves bytes between RAM and video memory while the CPU does other work. The queue uses one of two copiers, in both directions, and runs one copy at a time: the PVR's own DMA (the default), or channel 3 of the SH-4's DMA controller (the DMAC). A copy that runs while the CPU is sending vertices to the tile accelerator (through the store queues) is suspected of hanging the console. This queue is the one part of the program that starts copies. It starts them only after a scene has been handed to the PVR, and it lets each scene begin only once the copy that is running has ended, so a copy never runs beside a vertex send.

## What it does

Nothing shows on the screen. The game pushes jobs into a ring of 16 (`SH4DER_DMAQ_SLOTS`). Each job is one copy, up into video memory or down to RAM. The queue runs the jobs in the order they were pushed. It moves each job in pieces of at most 8 KB (`SH4DER_DMAQ_CHUNK`). The channel's end interrupt marks each piece done and starts the next, one piece at a time in either direction. When a job is done, the queue writes 1 into the job's done flag and calls its callback. A failed job gets -1.

The gate decides when a piece may start:

| Moment | The gate | What happens |
|---|---|---|
| A scene is handed off (`sh4der_pvrx_scene_finish`, or the finish wrap) | Opens | The next piece starts at once, and each piece that ends starts the next |
| A scene begins (`sh4der_pvrx_scene_begin`, or the begin wrap) | Shuts | The begin waits for the piece that is running to end (one piece at most), then the program sends its vertices with no copy running. A running copy is never stopped |
| No scene has begun yet (loading) | Open | Jobs run as soon as they are pushed |
| `sh4der_dmaq_pause()` | Shuts, and stays shut through scene finishes | The running piece is waited for, as at a scene's begin. Pushes are still taken and wait |
| `sh4der_dmaq_resume()` after the last pause | Opens, or at the next finish if a scene is open | The waiting jobs start |

A budget can cap the copying in each gap between scenes: the bytes the queue may start from one scene's hand-off to the next scene's begin (`SH4DER_DMAQ_CH3_BUDGET` for channel 3, none for the PVR's DMA, or `sh4der_dmaq_budget()` while the program runs). The piece that reaches the budget is cut to fit, and nothing more starts until the next hand-off. The copies run while the PVR renders the scene. A smaller budget moves fewer bytes per frame; its effect on frame time is measured in the hardware ledger (BUS-072). Why the budget helps has not been measured. 0 means no limit. `sh4der_dmaq_wait()` lifts the budget until the next hand-off, so a loading screen that draws no scene still empties the queue.

A piece still running 50 ms after its start (`SH4DER_DMAQ_STALL_US`) is overdue, and something is wrong with the channel. The queue then halts: every job left fails with -1, pushes return `SH4DER_DMAQ_OFF`, and the program carries on without it. `sh4der_dmaq_shutdown()` and `sh4der_dmaq_init()` turn it on again once the channel is idle.

A weapon swap is two jobs: copy the old weapon's textures down to RAM, which frees their space, then copy the new weapon's textures up into that space. The download has finished before the upload starts, because the jobs run in order.

## Which channel

| Channel | Call | Copy speed | Frame cost |
|---|---|---|---|
| The PVR's own DMA | `sh4der_dmaq_init()` | The slower of the two for uploads | No budget by default |
| DMAC channel 3 | `sh4der_dmaq_init_on(SH4DER_DMAQ_CH3)` | Faster than the PVR's DMA for uploads, the same for downloads | Uses `SH4DER_DMAQ_CH3_BUDGET`, 32 KB per gap between scenes, by default: it holds each frame's copies down, and leaves the copy rate as it was (BUS-072) |

Use the PVR's DMA unless you need the faster uploads. Figures are in the [hardware ledger](../hardware/ledger-bus-dma.md) (BUS-061, BUS-068, BUS-072).

### What else uses the DMA controller

The SH-4's DMA controller (DMAC) has four channels and one shared control register (DMAOR), and several copiers use it. Two of them are both called "PVR DMA", which is easy to mix up:

| Copier | Channel | Used by |
|---|---|---|
| The PVR's own copy engine (PVR-DMA, Holly registers from 0xa05f7c00) | 0, in DDT mode (BUS-074) | This queue's default channel, and pvrx's copies (`sh4der_pvrx_vram_download`, `sh4der_pvrx_vram_upload`) |
| The GD-ROM's DMA (G1) and G2 DMA | 0, in DDT mode (reported, BUS-074) | KallistiOS's disc reads (`cdrom_read_sectors` with DMA) and sound RAM copies |
| KallistiOS's `pvr_dma_transfer` (its "PVR DMA", the tile accelerator path) | 2 | KallistiOS's vertex DMA mode and its texture DMA calls |
| KallistiOS's SCI (serial) driver | 1 | KallistiOS's SCI transfers |
| Free for programs | 3 | This queue with `SH4DER_DMAQ_CH3` |

So PVR-DMA shares channel 0 with the GD-ROM, and KallistiOS's `pvr_dma_transfer` is a different copier on channel 2. Channels 1 and 2 are in KallistiOS's source and channel 0 for PVR-DMA is in the hardware documentation; channel 0 for the GD-ROM's and G2's DMA is reported only ([BUS-074](../hardware/ledger-bus-dma.md)). Because all four channels share DMAOR, an address error on any of them stops them all ([BUS-075](../hardware/ledger-bus-dma.md)).

## How to add it

1. **After `pvr_init`,** call `sh4der_pvrx_wait_hook(1);`, then `sh4der_dmaq_init();` for the PVR's own DMA, or `sh4der_dmaq_init_on(SH4DER_DMAQ_CH3);` for channel 3 (see "Which channel" above). A channel 3 queue uses `SH4DER_DMAQ_CH3_BUDGET`, 32 KB per gap between scenes, by default: it holds each frame's copies down so frames stay short, and leaves the copy rate as it was. It returns 1 when the queue is on. From then on the queue owns its channel and the channel's end interrupt; with the PVR's DMA, pvrx refuses its blocking copies (`sh4der_pvrx_vram_download`, `sh4der_pvrx_vram_upload`). It returns 0 when the channel is already running a copy that is not the queue's, or, for channel 3, when the DMA controller is stopped.
2. **Begin every scene with `sh4der_pvrx_scene_begin()`** and end it with `sh4der_pvrx_scene_finish()`, or link both of pvrx's wraps (see [PVR Extensions](pvrx.md)). The gate sees only the scenes pvrx sees.
3. **Push a job** when you need a copy:

       sh4der_dmaq_job_t j = { 0 };
       j.dir = SH4DER_DMAQ_DOWN;              /* or SH4DER_DMAQ_UP */
       j.vram = (uint32_t)old_weapon_tex;     /* a pvr_ptr_t's value */
       j.ram = backup;                        /* 32-byte aligned RAM */
       j.bytes = 131072;                      /* whole 32-byte units */
       j.area = SH4DER_PVRX_AREA_64;
       j.done = &weapon_down_done;            /* volatile int32_t: 0, then 1 or -1 */
       int ticket = sh4der_dmaq_push(&j);

   Push the upload into the same `vram` right after. The call returns a ticket (0 or more), `SH4DER_DMAQ_FULL` when the ring is full (push it again next frame), or `SH4DER_DMAQ_BAD` when the job is wrong. `sh4der_dmaq_done(ticket)` says whether a job has finished, and its done flag says how.
4. **Stop drawing the texture before you push its copy,** and draw it again only once its done flag reads 1. Push the copy in a frame whose scene does not draw it, after the wait for the scene that last drew it (`sh4der_pvrx_wait_idle`).
5. **Free or reuse a video memory block only after every copy into or out of it is done:** its job's done flag reads 1, or `sh4der_dmaq_wait` has returned 0. A done flag of -1 does not free it: a job fails with -1 when the queue halts, and its copy may still be running. A `pvr_mem_free` while a download still reads the block, or a new texture loaded into it while an upload still writes it, gives a mixed picture. The same goes for the job's RAM.
6. **At a load,** push the jobs and call `sh4der_dmaq_wait(timeout_us)` between scenes. It sleeps until the queue is empty and returns 0, or -1 when the time ran out. Inside an open scene it returns `SH4DER_DMAQ_MISUSE` at once, because the gate is shut and nothing would move.
7. **Around every GD-ROM read,** call `sh4der_dmaq_pause()` before it and `sh4der_dmaq_resume()` after it:

       const uint64_t give_up = timer_us_gettime64() + 2000000u;   /* 2 s */

       while (!sh4der_dmaq_pause()) {         /* 0: a copy may still run; nothing changed */
           if (timer_us_gettime64() >= give_up)
               return -1;                     /* report a failed read; never read beside it */
           thd_sleep(1);
       }
       fs_read(f, buf, len);
       sh4der_dmaq_resume();

   The pause waits for the running piece, at most 50 ms. It returns 1 when the queue is paused and the channel is idle: start the read, then resume once. It returns 0 when a copy may still be running (the queue has halted on an overdue piece, or something else started a copy). The pause is then undone: do not start the read and do not resume, but call `sh4der_dmaq_pause()` again later. Give the retries a limit: after a halt the channel can stay busy, and a loader that waits without one hangs. Pauses nest: two pauses that returned 1 need two resumes. A scene's finish does not open a paused gate; only the last resume does. While paused, do not call pvrx's blocking copies (`sh4der_pvrx_vram_download`, `sh4der_pvrx_vram_upload`): they use the PVR's DMA on channel 0, beside the disc read. A resume returns 1 when the gate opened, 0 when it stays shut (another pause, or a scene is open: the gate then opens at that scene's finish), and `SH4DER_DMAQ_MISUSE` with no pause to resume. The pause also works while the queue is off, and still holds after `sh4der_dmaq_init()`.
8. **At exit,** between scenes: call `sh4der_dmaq_shutdown()` until it returns 1, then `sh4der_pvrx_wait_hook(0);`, then `pvr_shutdown();`. Every job still waiting fails with -1. The shutdown waits for the running piece to end, at most 50 ms as at a scene's begin, and never stops a copy. It returns 1 when the channel is idle and given back: for channel 3, its registers as `sh4der_dmaq_init_on()` found them, with its enable bit off, and KallistiOS's handler for its end interrupt; for the PVR's DMA, pvrx's blocking copies allowed again. It returns 0 when a copy may still be running: the channel then stays held, and you must not free or reuse the RAM or video memory of the jobs you pushed, and you must not call `pvr_shutdown()`. Call `sh4der_dmaq_shutdown()` again later; it gives the channel back once it reads idle.

`sh4der_dmaq_state()` gives the queue's counts for an overlay: jobs copied and failed, bytes and busy time each way, pieces overdue and whether the queue has halted, and how often and how long scene begins waited.

## Settings

| Name | Value | What it does |
|---|---|---|
| `SH4DER_DMAQ_SLOTS` | `16u` | Jobs the ring holds, 32 bytes each |
| `SH4DER_DMAQ_CHUNK` | `8192u` | Bytes one start moves at most, in whole 32-byte units. A smaller piece shortens the wait at a scene's begin and costs more interrupts |
| `SH4DER_DMAQ_STALL_US` | `50000u` | A piece still running this long after its start is overdue: the queue halts and fails its jobs |
| `SH4DER_DMAQ_CH3_BUDGET` | `32768u` | Bytes a channel 3 queue may start in each gap between scenes, in whole 32-byte units; 0 is no limit. The PVR's DMA queue has no budget unless `sh4der_dmaq_budget(bytes)` gives it one; that call also overrides this value at any time, and the value is kept across `sh4der_dmaq_init_on()`. A channel 3 queue uses it by default, to keep frames short. A smaller budget moves fewer bytes per frame, so a large job takes more frames; while a piece runs, the copy rate is the same. Measured figures: BUS-072 |

## Pitfalls

- **Keep copies away from GD-ROM reads.** Bracket every GD-ROM read, and any other G1 DMA, with `sh4der_dmaq_pause()` and `sh4der_dmaq_resume()`, whichever channel the queue uses. A copy beside a disc read can hang the read ([BUS-060](../hardware/ledger-bus-dma.md)); the PVR's DMA and the GD-ROM's both run through channel 0 ([BUS-074](../hardware/ledger-bus-dma.md)). Never run pvrx's blocking copies while a GD-ROM read is under way.
- **Do not free or reuse video memory under a running copy.** Wait for the job's done flag to read 1, or for `sh4der_dmaq_wait` to return 0, before `pvr_mem_free` or before loading anything else into that block.
- **`sh4der_dmaq_wait` returns `SH4DER_DMAQ_MISUSE` while paused.** Nothing would move, so it does not sleep. Resume first.
- **A scene that pvrx does not see leaves the gate open.** A plain `pvr_scene_begin` without the begin wrap lets copies run while that scene's vertices are sent. Begin every scene through pvrx, or link the wrap.
- **A texture pushed during a scene is not there for that scene.** Copies start only at the finish. Draw a stand-in until the done flag reads 1.
- **The render runs while copies run.** After the finish, the PVR draws the scene from video memory while the queue copies. Never copy into video memory that a scene not yet rendered still draws from.
- **Do not touch a job's RAM until its done flag is set.** The queue writes the cache back over an upload's RAM and drops the cache over a download's RAM at each piece's start.
- **KallistiOS's vertex DMA mode is not kept apart.** With `dma_enabled` in `pvr_init`, KallistiOS sends the vertex buffer to the tile accelerator by another DMA after the finish, while the queue's copies run.
- **The callback runs inside the interrupt.** Keep it short. It may push a job.
- **A budget slows copies that run beside scenes.** With a budget, a job of N bytes takes at least N divided by the budget frames. Push big loads behind a loading screen and call `sh4der_dmaq_wait()`, which lifts the budget.
- **A running copy is never stopped.** A scene's begin always waits for the running piece to end; keep `SH4DER_DMAQ_CHUNK` small enough that this wait is short.
- **One owner of channel 3.** With `SH4DER_DMAQ_CH3`, a game must not use DMAC channel 3 itself (KallistiOS's own drivers do not). The queue never touches channels 0, 1 and 2, and writes DMAOR only to clear an address error, with the value it read at init.
- **An address error stops every channel, not only the queue's.** An address error flag in DMAOR stops all four DMAC channels, the GD-ROM's DMA on channel 0 included ([BUS-075](../hardware/ledger-bus-dma.md)). Keep every job inside video memory and 32-byte aligned (`sh4der_dmaq_job_ok` checks this at the push). On channel 3 the queue sees the flag at once, writes DMAOR back so the other channels run again, and halts as for an overdue piece; the state counts it in `addr_errors`. On the PVR's DMA it shows only as an overdue piece.
- **Use the 64-bit area.** Jobs address video memory through `SH4DER_PVRX_AREA_64` (0x04000000 + offset), the window that `pvr_mem_malloc`'s pointers map to.
- **With channel 3, pvrx's PVR-DMA copies are not refused.** They run on channel 0, beside the queue's channel, so the glow, shafts and focus uploads are not refused either. Do not point one at video memory or RAM that a queued job still uses. With the PVR's DMA, pvrx's blocking copies refuse while the queue is on, and you must not call the low-level starts (`sh4der_pvrx_vram_download_start`, `sh4der_pvrx_vram_upload_start`) yourself.
- **Other writes into video memory are not gated.** `pvr_txr_load`, `sq_cpy` or a CPU loop that writes video memory between scenes runs beside the queue's copy. The gate keeps copies away from vertex sends only. Move those writes into the queue as upload jobs.
- **With the PVR's DMA queue, the library's per-frame uploads are refused.** The glow, shafts and focus effects copy their textures with `sh4der_pvrx_txr_upload`, which runs a blocking PVR-DMA copy. From `sh4der_dmaq_init()` until `sh4der_dmaq_shutdown()` returns 1, a queue on the PVR's DMA owns that channel, and every one of those copies is refused, in every frame. Glow keeps its last map, and shafts and focus draw nothing. Their textures start as zero bytes, so before any copy the first picture shows nothing odd.

## Related

- [PVR Extensions](pvrx.md): the scene calls, the waits and the low-level copies the queue drives.
- [Tools and safety](../start-here/genre-tools-and-safety.md): the guide that puts this queue with the other tools.

Header: [include/sh4der_dmaq.h](../../include/sh4der_dmaq.h). Build: [src/sh4der_dmaq.c](../../src/sh4der_dmaq.c) (Dreamcast only). Tests: [test/dmaq_test.c](../../test/dmaq_test.c) runs the queue on a host against a made-up channel. The console spike is [demo/dmaq/](../../demo/dmaq/).
