---
title: "PVR extras [pvrx]: waits, a video memory copy, error counts and a clip"
tags: [effect, pvrx, pvr, wait, dma, clip, tools]
updated: 2026-11-29
sources: [include/sh4der_pvrx.h, src/sh4der_pvrx.c, test/pvrx_test.c, AGENTS.md (Call order: pvrx, Waiting for the PVR), wiki/hardware/ledger-pvr.md PVR-117, PVR-123, PVR-133, PVR-136, wiki/hardware/ledger-bus-dma.md BUS-021, wiki/start-here/genre-tools-and-safety.md]
---
# PVR extras [pvrx]: waits, a video memory copy, error counts and a clip

**What you will learn:** the five things this layer adds on top of KallistiOS's PVR driver, what each one gained on a console, and the order to call them in.
**For:** a programmer whose program renders to a texture every frame, reads a render target back, or wants to know that a frame ran the tile accelerator out of room.

> **In plain words.** KallistiOS's wait for "the picture is drawn" goes to sleep and wakes on the next 10 millisecond tick of its scheduler, so a frame can lose 3 to 10 ms after the picture was already finished. This layer wakes the waiting program the moment the picture is done. It also adds a way to copy video memory into ordinary memory, counters for when the tile accelerator (the part that takes the triangles) overflowed, a read of which Holly (the PVR chip) revision the console has, and a safe way to change the screen clip. It is a layer: it calls KallistiOS and edits none of its files.

## Try this first

1. After every `pvr_init`, call `sh4der_pvrx_wait_hook(1)`. Before every `pvr_shutdown`, call `sh4der_pvrx_wait_hook(0)` (include/sh4der_pvrx.h; AGENTS.md "Call order: pvrx").
2. End EVERY scene, the screen's and each render target's, with `sh4der_pvrx_scene_finish`, never plain `pvr_scene_finish` (or link the wrap, `src/sh4der_pvrx_wrap.c` with `-Wl,--wrap=pvr_scene_finish`). It counts each finished scene for the layer's render-done count.
3. Where code waits for the PVR, call `sh4der_pvrx_wait_idle()` in place of `pvr_wait_ready(); pvr_wait_render_done();`. With the hook off it is KallistiOS's own two waits.
4. To read a render target back: wait for its render, then `sh4der_pvrx_vram_download(dst, target, bytes, SH4DER_PVRX_AREA_64, SH4DER_PVRX_END_POLL, SH4DER_PVRX_DMA_US)`. `dst` is 32-byte aligned RAM and `bytes` is a multiple of 32.
5. Settings: `SH4DER_PVRX_WAIT_US` = 100000u and `SH4DER_PVRX_DMA_US` = 200000u (include/sh4der_pvrx.h). ADVISED: the town's values; no test sets them. Only `sh4der_pvrx_wait_ready_poll` reads `SH4DER_PVRX_WAIT_US` and only the download reads `SH4DER_PVRX_DMA_US`; the woken waits have no timeout.

Which program gains: only one that waits for the PVR on every frame (a render target pass a frame). Check how often your wait runs before you change it, and compare the frame time before and after on a console. Where it is [on the guides](../start-here/genre-tools-and-safety.md): "PVR extras".

Header: [include/sh4der_pvrx.h](../../include/sh4der_pvrx.h). Build: `src/sh4der_pvrx.c` (Dreamcast only).

## What it does

| Call | What KallistiOS does | What this does | Where it ran |
|---|---|---|---|
| `sh4der_pvrx_wait_hook`, `sh4der_pvrx_wait_idle`, `sh4der_pvrx_scene_finish` | `pvr_wait_render_done` sleeps and wakes on the next scheduler tick | the render-done event also asks the scheduler to run the sleeper at once; the wait is still KallistiOS's | the test programs named below |
| `sh4der_pvrx_vram_download` | no call | a copy of video memory to RAM by the PVR's own DMA | the benchmark programs named below |
| `sh4der_pvrx_ta_errors`, `_since`, `_overflow` | hooks the tile accelerator's error events only in a debug build, and only logs | counts them and gives an overflow flag | the town's autorun runs |
| `sh4der_pvrx_revision` | no call | reads the chip's REVISION and the system block's SB_REVISION | two test programs |
| `sh4der_pvrx_clip_set` | the user clip command is the client's to send | sends a dummy polygon, then the clip (a workaround for a bug in Sega's list) | NOT RUN on a console |

The wait paragraphs of AGENTS.md ("Waiting for the PVR") are the rule: the polled wait is dropped and the woken wait is the one. `sh4der_pvrx_wait_hook(1)` or `(2)` installs the chained handler that also calls `thd_schedule(true)` (Falco Girgis's idea); every wait stays KallistiOS's sleeping wait, woken at once. Nobody polls a clock for render-done. `sh4der_pvrx_wait_hook` takes any non-zero value (1 and 2 alike) for this wait. `sh4der_pvrx_wait_render_done_poll` is KallistiOS's `pvr_wait_render_done`, woken at once while the hook is on; `sh4der_pvrx_wait_ready_poll` spins on `pvr_check_ready` and is the only wait here with a timeout (`SH4DER_PVRX_WAIT_US`, counted by `sh4der_pvrx_wait_timeouts`).

The inline part of the header (alignment, addresses, the counters' arithmetic, the clip words, the revision table) is plain C with no KallistiOS in it; `test/pvrx_test.c` checks it on a host. The maths uses SH4ZAM where it needs any.

## Call order

1. After `pvr_init` (and after any later `pvr_init`): `sh4der_pvrx_wait_hook(1)`. `sh4der_pvrx_ta_errors_hook(1)` too, if you want the overflow counts (opt-in). `sh4der_pvrx_revision` can be read at any time.
2. Finish every scene with `sh4der_pvrx_scene_finish`. Or compile `src/sh4der_pvrx_wrap.c` and link with `-Wl,--wrap=pvr_scene_finish` (both or neither), and every plain `pvr_scene_finish` in the program is counted.
3. Wait with `sh4der_pvrx_wait_idle()`. Follow it with `pvr_wait_render_done()` where a wrong return would corrupt something (before a tile table rewrite, a texture rewrite or a shutdown): it returns at once when nothing is rendering.
4. Overflow: `sh4der_pvrx_ta_errors(&a)` before the frame's first list, `(&b)` after its render-done wait, `sh4der_pvrx_ta_since(&b, &a, &d)`, `sh4der_pvrx_ta_overflow(&d)`. A 1 means the frame lost what was sent last: send less, or give `pvr_init` a larger vertex buffer or bins.
5. A download that overlaps other work: `_start`, your work, `_busy` now and then (reading it often slows the copy), `_end`.
6. User clip: compile one untextured header for the list at load. Inside the open list, send your own vertices, then `sh4der_pvrx_clip_set(&dummy_hdr, tx0, ty0, tx1, ty1)` (tiles of 32 pixels, both ends counted; `sh4der_pvrx_clip_tiles` from pixels), then the polygons whose headers have `PVR_USERCLIP_INSIDE` or `_OUTSIDE`. A 0 means refused, nothing sent.
7. At exit, before `pvr_shutdown`: `sh4der_pvrx_ta_errors_hook(0)`, `sh4der_pvrx_wait_hook(0)`.

Library code that waits (a pass, a layer) leaves the hook to the client: it calls the pvrx wait, says in its header that the client must end its own scenes through `sh4der_pvrx_scene_finish`, and never turns the hook on itself.

## Cost

| Item | Cost | Status |
|---|---|---|
| The sleeping wait's lateness (KallistiOS) | returns 2.9 to 9.9 ms after the render-done interrupt (4.6 ms, 2.9 ms and 9.9 ms for the three waits of the town's frame) | MEASURED, two runs, one console (PVR-117, PVR-133) |
| A polled wait's lateness (the earlier form) | 7 to 8 us after the interrupt | MEASURED, two runs, one console (PVR-117) |
| A town frame, both waits polled against sleeping | 39.9 -> 23.3 ms | MEASURED, two runs, one console (PVR-117) |
| The woken wait | one program's frame 24.96 -> 16.64 ms | MEASURED, one console, one run (the wait test, build wp7). The sleep-against-wake runs of the demos are NOT RUN |
| The same polling in the town's route runs, where the wait runs on about one frame in six | no gain; route A's map part got 2.8 ms slower on the SH-4, cause not found | MEASURED (the numbers), ESTIMATE (that the hook was on), OPEN (the 2.8 ms) (PVR-136) |
| Download by PVR-DMA, ended by its interrupt | 32 KB 869 us, 128 KB 3,461 us, 512 KB 13,742 us (about 37.6 to 38.1 MB/s) | MEASURED, one console (BUS-021) |
| A copy of 512 KB comes out exact | 0 bytes wrong | the header's word: no ledger row is named for it here |
| The render target pass the tile cut shortened | about 3.2 ms of PVR time a target pass; 3,312 -> 375 us for 20 tiles, 6,130 -> 3,760 us for 80 tiles | see [tilecut](tilecut.md) for the rows and status words |
| Polling the clock costs SH-4 bus time | not given a number | (SH4-075) |
| RAM | the counters and the wait state, a few words; your own buffer for a download | by size, as-stated |
| VRAM | 0 | |

## Recommended limits

- Use the wait hook only where a render-done wait runs on every frame, and compare the frame time with and without it on a console before you call it a gain.
- Do not edit KallistiOS. Do not change a sequence that was measured without a console run.
- A download needs 32-byte aligned RAM and a length in whole 32-byte units (`sh4der_pvrx_dma_round`). The PVR must not be rendering into the memory you read: wait for the render first.
- Version v0.05: no function has run on a console AS THIS LAYER. Each was lifted from a test program that ran, and the proof is of that program, not of this file. The suite entry `pvrx-check` is what proves each call; it is NOT RUN.

## Evidence

- The wake is the whole cause of the long frame: the sleeping wait returns on the scheduler's 100 Hz tick, the frame is 4.00 ticks of 9,983 us, and a woken or polled wait ends it (PVR-117 closes the question; PVR-133 repeats it). MEASURED, two runs, one console.
- The chain "render-done wakes the sleeper but does not ask the scheduler to run it" is DERIVED from reading KallistiOS, NOT run on its own.
- The Holly revision of the owner's console reads REVISION 0x0011 and SB_REVISION 0x0B, which is Holly 2.42 (DERIVED from the table; PVR-123).
- The user clip change has not run on a console.

## Test

`test/pvrx_test.c` checks the inline part on a host: alignment and address checks, the counters' wrap, the clip words and the revision table. Run it with `make test`. A console is the only test of the waits, the download and the clip.
