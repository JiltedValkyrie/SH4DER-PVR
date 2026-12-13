---
title: "PVR DMA Transfer Queue"
tags: [effect, dmaq, pvrx, pvr, dma, texture, streaming, tools]
updated: 2026-12-13
sources: [include/sh4der_dmaq.h, src/sh4der_dmaq.c, include/sh4der_pvrx.h, src/sh4der_pvrx.c, test/dmaq_test.c, demo/dmaq/dmaq_spike.c]
---
# PVR DMA Transfer Queue

**What you will learn:** how to move textures between RAM and video memory while a game runs, through one queue that owns the PVR's DMA channel, and which calls to make in what order.
**For:** a programmer whose game swaps graphics in and out of video memory as it plays: weapon textures on a weapon change, HUD pictures, streamed art.

> **In plain words.** The PVR's DMA (direct memory access) is a copier inside Holly, the Dreamcast's graphics and system chip. It moves bytes between RAM and video memory while the CPU does other work. It has one channel, so only one copy runs at a time. A copy that runs while the CPU is sending vertices to the tile accelerator (through the store queues) is suspected of hanging the console. This queue is the one part of the program that starts copies. It starts them only after a scene has been handed to the PVR, and it lets each scene begin only once the copy that is running has ended, so a copy never runs beside a vertex send.

## What it does

Nothing shows on the screen. The game pushes jobs into a ring of 16 (`SH4DER_DMAQ_SLOTS`). Each job is one copy, up into video memory or down to RAM. The queue runs the jobs in the order they were pushed. It moves each job in pieces of at most 8 KB (`SH4DER_DMAQ_CHUNK`). The DMA's end interrupt marks each piece done and starts the next. When a job is done, the queue writes 1 into the job's done flag and calls its callback. A failed job gets -1.

The gate decides when a piece may start:

| Moment | The gate | What happens |
|---|---|---|
| A scene is handed off (`sh4der_pvrx_scene_finish`, or the finish wrap) | Opens | The next piece starts at once, and each piece that ends starts the next |
| A scene begins (`sh4der_pvrx_scene_begin`, or the begin wrap) | Shuts | The begin waits for the piece that is running to end (one piece at most), then the program sends its vertices with no copy running. A running copy is never stopped |
| No scene has begun yet (loading) | Open | Jobs run as soon as they are pushed |
| `sh4der_dmaq_pause()` | Shuts, and stays shut through scene finishes | The running piece is waited for, as at a scene's begin. Pushes are still taken and wait |
| `sh4der_dmaq_resume()` after the last pause | Opens, or at the next finish if a scene is open | The waiting jobs start |

A piece still running 50 ms after its start (`SH4DER_DMAQ_STALL_US`) is overdue, and something is wrong with the channel. The queue then halts: every job left fails with -1, pushes return `SH4DER_DMAQ_OFF`, and the program carries on without it. `sh4der_dmaq_shutdown()` and `sh4der_dmaq_init()` turn it on again once the channel is idle.

A weapon swap is two jobs: copy the old weapon's textures down to RAM, which frees their space, then copy the new weapon's textures up into that space. The download has finished before the upload starts, because the jobs run in order.

## How to add it

1. **After `pvr_init`,** call `sh4der_pvrx_wait_hook(1);`, then `sh4der_dmaq_init();`. It returns 1 when the queue is on. From then on the queue owns the DMA channel, and the blocking copies `sh4der_pvrx_vram_download` and `sh4der_pvrx_vram_upload` refuse with -1.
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
5. **At a load,** push the jobs and call `sh4der_dmaq_wait(timeout_us)` between scenes. It sleeps until the queue is empty and returns 0, or -1 when the time ran out. Inside an open scene it returns `SH4DER_DMAQ_MISUSE` at once, because the gate is shut and nothing would move.
6. **Around every GD-ROM read,** call `sh4der_dmaq_pause()` before it and `sh4der_dmaq_resume()` after it:

       const uint64_t give_up = timer_us_gettime64() + 2000000u;   /* 2 s */

       while (!sh4der_dmaq_pause()) {         /* 0: a copy may still run; nothing changed */
           if (timer_us_gettime64() >= give_up)
               return -1;                     /* report a failed read; never read beside it */
           thd_sleep(1);
       }
       fs_read(f, buf, len);
       sh4der_dmaq_resume();

   The pause waits for the running piece, at most 50 ms. It returns 1 when the queue is paused and the channel is idle: start the read, then resume once. It returns 0 when a copy may still be running (the queue has halted on an overdue piece, or something else started a copy). The pause is then undone: do not start the read and do not resume, but call `sh4der_dmaq_pause()` again later. Give the retries a limit: after a halt the channel can stay busy, and a loader that waits without one hangs. Pauses nest: two pauses that returned 1 need two resumes. A resume returns 1 when the gate opened, 0 when it stays shut (another pause, or a scene is open: the gate then opens at that scene's finish), and `SH4DER_DMAQ_MISUSE` with no pause to resume. The pause also works while the queue is off, and still holds after `sh4der_dmaq_init()`.
7. **At exit,** between scenes: call `sh4der_dmaq_shutdown()` until it returns 1, then `sh4der_pvrx_wait_hook(0);`, then `pvr_shutdown();`. Every job still waiting fails with -1. The shutdown waits for the running piece to end, at most 50 ms as at a scene's begin, and never stops a copy. It returns 1 when the channel is idle and given back. It returns 0 when a copy may still be running: the channel then stays claimed, and you must not free or reuse the RAM or video memory of the jobs you pushed, and you must not call `pvr_shutdown()`. Call `sh4der_dmaq_shutdown()` again later; it gives the channel back once it reads idle.

`sh4der_dmaq_state()` gives the queue's counts for an overlay: jobs copied and failed, bytes and busy time each way, pieces overdue and whether the queue has halted, and how often and how long scene begins waited.

## Settings

| Name | Value | What it does |
|---|---|---|
| `SH4DER_DMAQ_SLOTS` | `16u` | Jobs the ring holds, 32 bytes each |
| `SH4DER_DMAQ_CHUNK` | `8192u` | Bytes one start moves at most, in whole 32-byte units. A smaller piece shortens the wait at a scene's begin and costs more interrupts |
| `SH4DER_DMAQ_STALL_US` | `50000u` | A piece still running this long after its start is overdue: the queue halts and fails its jobs |

## Pitfalls

- **A copy beside a GD-ROM read can hang the read.** A disc read hung while the queue was copying ([BUS-060](../hardware/ledger-bus-dma.md)). The suspected cause is that the GD-ROM's DMA (G1) and the PVR's DMA both run through channel 0 of the SH-4's DMA controller; that is not yet shown. During a load no scene runs, so the gate stays open and the queue's pieces follow each other right beside the disc read. Bracket every GD-ROM read, and any other G1 DMA, with `sh4der_dmaq_pause()` and `sh4der_dmaq_resume()`. The same goes for pvrx's blocking copies (`sh4der_pvrx_vram_download`, `sh4der_pvrx_vram_upload`): never run one while a GD-ROM read is under way.
- **`sh4der_dmaq_wait` returns `SH4DER_DMAQ_MISUSE` while paused.** Nothing would move, so it does not sleep. Resume first.
- **A scene that pvrx does not see leaves the gate open.** A plain `pvr_scene_begin` without the begin wrap lets copies run while that scene's vertices are sent. Begin every scene through pvrx, or link the wrap.
- **A texture pushed during a scene is not there for that scene.** Copies start only at the finish. Draw a stand-in until the done flag reads 1.
- **The render runs while copies run.** After the finish, the PVR draws the scene from video memory while the queue copies. Never copy into video memory that a scene not yet rendered still draws from.
- **Do not touch a job's RAM until its done flag is set.** The queue writes the cache back over an upload's RAM and drops the cache over a download's RAM at each piece's start.
- **KallistiOS's vertex DMA mode is not kept apart.** With `dma_enabled` in `pvr_init`, KallistiOS sends the vertex buffer to the tile accelerator by another DMA after the finish, while the queue's copies run.
- **The callback runs inside the interrupt.** Keep it short. It may push a job.
- **A running copy cannot be stopped reliably.** Writing 0 to the PVR DMA's enable cannot be relied on to halt a copy already under way at once: the copy may run on for a while. The queue never tries. A scene's begin always waits for the running piece to end; keep `SH4DER_DMAQ_CHUNK` small enough that this wait is short.
- **An end interrupt that finds the channel still busy is ignored.** The queue writes nothing to the channel then, and the piece stays running in its books until the next scene's begin or finish finds the channel idle. The next piece waits for that, up to one frame. The state counts these ends in `ends_busy`.
- **One owner.** Nothing else may start a PVR DMA copy while the queue is on. The queue ignores an end it did not start, and counts a start the channel refused.
- **The low-level starts are not refused.** While the queue is on, pvrx refuses only its blocking copies. `sh4der_pvrx_vram_download_start` and `sh4der_pvrx_vram_upload_start` still work, because the queue calls them itself. A program that calls them takes the channel from under the queue.
- **Other writes into video memory are not gated.** `pvr_txr_load`, `sq_cpy` or a CPU loop that writes video memory between scenes runs beside the queue's copy. The gate keeps copies away from vertex sends only. Move those writes into the queue as upload jobs.

## Related

- [PVR Extensions](pvrx.md): the scene calls, the waits and the low-level copies the queue drives.
- [Tools and safety](../start-here/genre-tools-and-safety.md): the guide that puts this queue with the other tools.

Header: [include/sh4der_dmaq.h](../../include/sh4der_dmaq.h). Build: [src/sh4der_dmaq.c](../../src/sh4der_dmaq.c) (Dreamcast only). Tests: [test/dmaq_test.c](../../test/dmaq_test.c) runs the queue on a host against a made-up channel. The console spike is [demo/dmaq/](../../demo/dmaq/).
