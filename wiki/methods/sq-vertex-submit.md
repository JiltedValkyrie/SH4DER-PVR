---
title: Direct store-queue vertex submit
tags: [method, performance, store-queues]
updated: 2026-11-28
sources: [third_party/sh4zam-dce/include/sh4zam_dce/shz_dce_sqsend.h, include/sh4der_sqsend.h, demo/psm/sqbench/sqbench_spike.c]
---
# Direct store-queue vertex submit

**What you will learn:** how to send thousands of triangles a frame to the Dreamcast graphics chip at the hardware bus ceiling, and why staging vertices in a RAM buffer is more than twice as slow.
**For:** anyone whose scene sends hundreds or thousands of vertices per frame and wants to spend less SH-4 time feeding the Tile Accelerator.

## What it does

Every triangle vertex the Dreamcast graphics chip draws is a 32-byte record. The SH-4 CPU has two 32-byte store queues (SQ0 and SQ1) built to burst 32 bytes straight to the Tile Accelerator while the CPU fills the other queue.

If a program copies vertices into an 8 KB RAM buffer first and flushes that buffer with `pvr_prim`, the CPU writes every vertex twice and pushes useful scene data out of its 16 KB operand cache. If it instead writes each vertex straight into SQ0 and SQ1 in turn, keeps the vertex fields packed into 32-byte (textured) or 16-byte (untextured) records, and prefetches two vertices ahead (`SHZ_PREFETCH`), it reaches the hardware bus floor.

The routines live in `third_party/sh4zam-dce/include/sh4zam_dce/shz_dce_sqsend.h` (`shz_dce_sqsend_*`), with `include/sh4der_sqsend.h` as a thin forward.

## Measured on a console

**MEASURED** (one console, 2026-11-28, `demo/psm/sqbench/`, 11,000 vertices/frame = 6,000 textured ground + 5,000 untextured model strip vertices across 530 strips):

### Uncontended TA bus (`sqb5`, PVR idle via `sh4der_pvrx_wait_idle`)

| Stage | Method | Send ms/frame | ns/vertex | Gap to floor |
| --- | --- | --- | --- | --- |
| (f) | KOS `pvr_dr_target`/`commit` (SoA) | 2.56 ms | 232 ns | +64 ns |
| (g) | KOS `pvr_dr_target`/`commit` (AoS + `SHZ_PREFETCH`) | 2.54 ms | 231 ns | +63 ns |
| (d) | `shz_dce_sqsend_ground_aos` / `_model_aos` (register SQ, C) | 2.14 ms | 195 ns | +27 ns |
| (h) | **`shz_dce_sqsend_ground` / `_model` (`FSCHG FMOV.D`, default)** | **2.01 ms** | **183 ns** | **+15 ns** |
| (e) | Pre-packed 32 B `pvr_vertex_t` via `pvr_prim` (bus floor) | 1.85 ms | 168 ns | 0 ns |

### Concurrent PVR render (`sqb1`, `pvr_wait_ready` only — PVR active on bus during submit)

| Stage | Method | Send ms/frame | ns/vertex |
| --- | --- | --- | --- |
| (a) | 8 KB `ta_run` staging (`MOVCA` + out-of-line sink + `pvr_prim` + `OCBI`) | 7.21 ms | 655 ns |
| (b) | Direct register SQ0/SQ1 ping-pong, separate SoA arrays | 2.84 ms | 258 ns |
| (c) | Direct SQ + 32 B / 16 B AoS + `SHZ_PREFETCH` (per-strip call) | 2.72 ms | 248 ns |
| (d) | Inline AoS + `SHZ_PREFETCH` + peeled EOL (`shz_dce_sqsend_*_aos`) | 2.71 ms | 246 ns |
| (e) | Pre-packed 32 B `pvr_vertex_t` via `pvr_prim` (contended bus floor) | 2.70 ms | 245 ns |

Why the floor differs (`245 ns/v` vs `168 ns/v`): `sqb1` used `pvr_wait_ready()` only, so the previous frame's PVR render contended on the Holly bus during SH-4 submission (+77 ns/v). `sqb5` used `sh4der_pvrx_wait_idle()`, measuring the uncontended TA bus floor (`168 ns/v`) where `FSCHG FMOV.D` (`183 ns/v`) beats KOS `pvr_dr` (`231 ns/v`) by **48 ns/v** and register-C (`195 ns/v`) by **12 ns/v**.

## Try this first

1. Pack your textured vertices once (or after projection) into a 32-byte-aligned `shz_dce_sqsend_gvtx_t` array with `shz_dce_sqsend_pack_ground`, and untextured vertices into `shz_dce_sqsend_mvtx_t` with `shz_dce_sqsend_pack_model`.
2. Inside `pvr_list_begin(...)` .. `pvr_list_end()`:
   - Send your compiled polygon header with `pvr_prim(&hdr, sizeof hdr)`.
   - Call `uint32_t sq = shz_dce_sqsend_begin();`.
   - Stream strips with `sq = shz_dce_sqsend_ground_aos(sq, row0, row1, cols)` or `sq = shz_dce_sqsend_model_aos(sq, verts, idx, count)` (or single vertices with `shz_dce_sqsend_vtx` / `shz_dce_sqsend_vtx_col`).
   - Hand the pointer back with `shz_dce_sqsend_end(sq);` before the next `pvr_prim` or `pvr_list_end()`.

## Rules to keep it safe

- **Never call outside `pvr_list_begin()` .. `pvr_list_end()`.** KallistiOS locks the store queues to the Tile Accelerator (`0x10000000`) inside `pvr_list_begin()` and unlocks them on `pvr_list_end()`.
- **Always call `shz_dce_sqsend_end(sq)` before any KallistiOS `pvr_prim` or `pvr_dr_*` call**, so KallistiOS sees the updated SQ ping-pong phase.
- **Keep AoS arrays 32-byte aligned** (`__attribute__((aligned(32)))`) so each `SHZ_PREFETCH` pulls one full textured vertex (or two untextured vertices) with zero cache-line splits.
- **Skip for tiny draws.** A pass that only sends a few quads (for example 4–24 vertices) gains less than 10 microseconds; keep plain `pvr_prim` there.

## Related

- [What do you want to make?](../start-here/what-do-you-want.md)
- [Hardware ledger: bus and DMA](../hardware/ledger-bus-dma.md) (BUS-002, BUS-003)
- [Hardware ledger: SH-4](../hardware/ledger-sh4.md) (SH4-002, SH4-004, SH4-005)
