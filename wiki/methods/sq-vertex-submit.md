---
title: "Store-queue vertex submit [sqsend]"
tags: [method, performance, store-queues]
updated: 2026-12-06
sources: [third_party/kosmaths/include/ksma_sqsend.h, include/sh4der_sqsend.h, example/sqsend.c, third_party/kosmaths/tests/sh4/sqsend_check.c, wiki/hardware/ledger-bus-dma.md, AGENTS.md]
---
# Store-queue vertex submit [sqsend]

**What you will learn:** how to send thousands of triangle corners a frame to the Dreamcast graphics chip through the SH-4's store queues, and the rules that keep it safe.
**For:** anyone whose scene sends hundreds or thousands of vertices a frame and wants to spend less CPU time feeding the Tile Accelerator (the TA, the part of the chip that takes the triangles).

Your program hands the graphics chip a list of corners (vertices) every frame. The plain way copies each corner into a waiting buffer in main memory and then copies the buffer to the chip. The sender writes each corner straight into one of the SH-4's two small outboxes (the store queues), and one instruction posts it to the chip while the other outbox is being filled. You keep your vertices packed in one fixed shape, call the sender once for each strip of triangles, and tell KallistiOS when you are done.

## What it does

A triangle vertex for the chip is a 32-byte record. The SH-4 has two 32-byte store queues, built to burst 32 bytes to the TA while the CPU fills the other. Copying vertices to a RAM buffer first writes each vertex twice and pushes scene data out of the 16 KB operand cache. The sender skips the buffer: it packs fields into 32-byte (textured) or 16-byte (untextured) records and prefetches ahead. In the console runs recorded in the [bus and DMA ledger](../hardware/ledger-bus-dma.md), the sender gives no clear gain over `pvr_prim` on records you packed in advance. That ledger is the project's record of facts measured on a real console. The gain is over KallistiOS's per-vertex call and a staging buffer (the waiting buffer described above).

The routines live in `third_party/kosmaths/include/ksma_sqsend.h` (`ksma_sqsend_*`), with `include/sh4der_sqsend.h` as a header that only passes the calls on to the real file (`sh4der_sqsend_*`). Use the library's sender; do not copy it into your program.

## How to use it

These are the steps, in order:

1. Pack your vertices once, not every frame: textured into `ksma_sqsend_gvtx_t` with `ksma_sqsend_pack_ground`, untextured into `ksma_sqsend_mvtx_t` with `ksma_sqsend_pack_model`. Put the arrays on a multiple of 32 bytes (`__attribute__((aligned(32)))`).
2. Inside `pvr_list_begin(...)` to `pvr_list_end()`, send your compiled polygon header with `pvr_prim(&hdr, sizeof hdr)`.
3. `uint32_t sq = ksma_sqsend_begin();`
4. Send strips: `sq = ksma_sqsend_ground_aos(sq, row0, row1, cols)` or `sq = ksma_sqsend_model_aos(sq, verts, idx, count)`. For single vertices use `ksma_sqsend_vtx` or `ksma_sqsend_vtx_col`.
5. `ksma_sqsend_end(sq);` before the next `pvr_prim`, `pvr_dr_*` call or `pvr_list_end()`.

## Which to pick

- **Packed 16 or 32-byte vertices** (the senders whose names end in `_aos`, which take vertices packed in advance as the steps above describe): they write the command word themselves. The command word is the first word of each vertex record. It tells the chip whether that vertex is a normal one or the last one of its strip.
- **32-byte records** (`ksma_sqsend_rec_t`):
  - `ksma_sqsend_ground`: textured strips from two rows of records.
  - `ksma_sqsend_model_batch`: many indexed strips of one length (alias `sh4der_sqsend_model_batch`).
  - `ksma_sqsend_model`: one indexed strip. For a mesh of many strips, call `ksma_sqsend_model_batch` once; each one-strip call sets up the FPU again.
  - `ksma_sqsend_rec_put_c`: one record by hand, flushed through KallistiOS's `sq_flush` (alias `sh4der_sqsend_rec_put_c`). The record needs to be on a multiple of 4 bytes only.
- **Skip it for tiny draws.** A pass that sends only a few quads (4 to 24 vertices) gains almost nothing; keep `pvr_prim` there.

The aliases exist on a Dreamcast build only. On a host there are only the packers and the plain-C references (`sh4der_sqsend_*_ref`) the senders are checked against; `example/sqsend.c` runs on a host.
- **Headers between strips:** `ksma_sqsend_hdr` (a `pvr_poly_hdr_t`) and `ksma_sqsend_hdr32` (any 32-byte header on a multiple of 4 bytes), aliases `sh4der_sqsend_hdr` and `sh4der_sqsend_hdr32`. A debug build stops on a header whose first word is 0, because the chip would read it as the end of the list.

## Settings to start from

- `KSMA_SQSEND_STAMP`, default `0`: the sender sends each record's command word as the record holds it. Set it to `1` and the sender writes the command word itself, so the word in the record is never sent.

## Pitfalls

- **Direct lists only, never a vertex-DMA list.** A direct list is one where the CPU writes each vertex straight to the chip through the store queues. A DMA list is one where the DMA hardware (the part of the console that copies memory without the CPU) copies the vertices. KallistiOS points the store queues at the TA for a direct list only. In a DMA list they point wherever the last user left them (a texture upload leaves them on video memory), and your corners are written there. A debug build checks it.
- **A record whose command word is 0 ends the whole list.** With the record senders (the ones that take 32-byte records, see [Which to pick](#which-to-pick)) and `KSMA_SQSEND_STAMP` at `0`, every record of a strip but the last must hold `PVR_CMD_VERTEX`, which is the command for a normal vertex. The last record of a strip holds `PVR_CMD_VERTEX_EOL`, the command for the last vertex of a strip. An unfilled array has command words of 0, and everything after it is lost. A debug build stops on such a word.
- **After the first vertex sent into each queue, the 16-byte senders write five of the eight 32-bit words in each 32-byte store-queue block and leave the other three as the queue already holds them.** The first vertex sent into each queue writes all eight words. Nothing else may use the store queues during one of their calls (an interrupt handler that does would change those words).
- **Always call the end function before any KallistiOS `pvr_prim` or `pvr_dr_*` call**, so KallistiOS knows how far the store queues have got.
- **Keep arrays aligned to 32 bytes.** Records off a multiple of 8 are sent the slow plain-C way.
- **Do not mix with vertices waiting in a RAM array.** If you have copied vertices into a RAM array and not yet sent them, send that array with `pvr_prim` first, so that the vertices reach the chip in the order you wrote them.

## Checks

Every sender's store-queue transfers equal those of its plain-code version, word for word, when the SH-4 code runs in an interpreter (a program on the PC that carries out SH-4 instructions one at a time, explained in [host test first](host-test-first.md)). The check is `third_party/kosmaths/tests/sh4/sqsend_check.c`. The earlier sender results are in the [bus and DMA ledger](../hardware/ledger-bus-dma.md). The newer byte check is recorded there in the text, but has no table row of its own. How far each part has been proven is on the [maturity page](../features.md).

## Related

- [What do you want to make?](../start-here/what-do-you-want.md)
- [Hardware ledger: bus and DMA](../hardware/ledger-bus-dma.md)
- [Hardware ledger: SH-4](../hardware/ledger-sh4.md)
- [Forward+ shading on the PVR2](forward-plus-pvr.md)
