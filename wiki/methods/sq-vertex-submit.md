---
title: Direct store-queue vertex submit
tags: [method, performance, store-queues]
updated: 2026-11-29
sources: [third_party/sh4zam-dce/include/sh4zam_dce/shz_dce_sqsend.h, include/sh4der_sqsend.h, demo/psm/sqbench/sqbench_spike.c, demo/psm/sqbench/sqb8_spike.c, demo/psm/sqbench/sqb11_spike.c, third_party/sh4zam-dce/tests/sh4/sqsend_check.c]
---
# Direct store-queue vertex submit

> **In plain words [sqsend].** Your program hands the graphics chip a list of triangle corners (vertices) every frame. The slow way copies each corner into a waiting buffer in main memory and then copies the buffer to the chip. The sender writes each corner straight into one of the SH-4's two small outboxes (the store queues), and one instruction posts it to the chip while the other outbox is being filled. You keep your vertices packed in one fixed shape, call the sender once for each strip of triangles, and tell KallistiOS when you are done. In our one-console spike run it was 246 ns a vertex against 655 for the buffer way (BUS-054, MEASURED). The step by step order is in [AGENTS.md "Call order: sqsend"](../../AGENTS.md); a program you can run on a PC, with no console, is `example/sqsend.c`.

## Try this first (the three rules that matter)

1. **Direct lists only, never a vertex-DMA list.** Call the sender only between `pvr_list_begin()` and `pvr_list_end()` of a normal (direct) list. In a DMA list the outboxes point somewhere else (a texture upload leaves them on video memory) and your corners would be written there. A debug build checks it.
2. **Every corner of a strip but its last holds `PVR_CMD_VERTEX`; the last holds the end-of-strip word.** A record whose first word is 0 (an unfilled array) tells the chip the whole list is over. Or build with `-DSHZ_DCE_SQSEND_STAMP=1`, and the sender writes that word for you. The default is 0 (ADVISED to stay there until the console test sqb11 has run; its cost is NOT RUN).
3. **Keep your arrays on a multiple of 32 bytes** (`__attribute__((aligned(32)))`), and call `shz_dce_sqsend_end` (`sh4der_sqsend_end`) before any `pvr_prim`, `pvr_dr_target` or `pvr_list_end`. Use the library's sender; do not copy it into your program.

Defaults, by name: `shz_dce_sqsend_ground` (textured strips from two rows of 32-byte records), `shz_dce_sqsend_model_batch` (many indexed strips of one length), `shz_dce_sqsend_model` (one indexed strip). The hardware numbers are in the ledger: [BUS-054, BUS-055, BUS-056](../hardware/ledger-bus-dma.md), one console, one run each (MEASURED), and all of them ran the version before v0.13, which is NOT RUN on a console.

**What you will learn:** how to send thousands of triangles a frame to the Dreamcast graphics chip close to the fastest path measured, and why staging vertices in a RAM buffer was more than twice as slow in our run.
**For:** anyone whose scene sends hundreds or thousands of vertices per frame and wants to spend less SH-4 time feeding the Tile Accelerator.

## What it does

Every triangle vertex the Dreamcast graphics chip draws is a 32-byte record. The SH-4 CPU has two 32-byte store queues (SQ0 and SQ1) built to burst 32 bytes straight to the Tile Accelerator while the CPU fills the other queue.

If a program copies vertices into an 8 KB RAM buffer first and flushes that buffer with `pvr_prim`, the CPU writes every vertex twice and pushes useful scene data out of its 16 KB operand cache. If it instead writes each vertex straight into SQ0 and SQ1 in turn, keeps the vertex fields packed into 32-byte (textured) or 16-byte (untextured) records, and prefetches two vertices ahead (`SHZ_PREFETCH`), it came within 1 ns a vertex of `pvr_prim` sending pre-packed records, the fastest path in that run (`sqb1`, one console). Later runs with the graphics chip idle were faster still: the fastest measured is 162 ns a vertex cold and 159 warm (`sqb8`, below).

The routines live in `third_party/sh4zam-dce/include/sh4zam_dce/shz_dce_sqsend.h` (`shz_dce_sqsend_*`), with `include/sh4der_sqsend.h` as a thin forward.

## Run on a console

One console (Holly 2.42), one run each (2026-11-28 and 29, `demo/psm/sqbench/`, 11,000 vertices a frame = 6,000 textured ground + 5,000 untextured model strip vertices across 530 strips). The numbers were read off the result pages; the rows for sqb1, sqb5 and sqb8 are now in the [hardware ledger](../hardware/ledger-bus-dma.md) (BUS-054, BUS-055, BUS-056, 2026-11-28 and 29; sqb7's figures were not written down, so it has no row). Every run below used the library's v0.12 code: the v0.13 senders (they save the caller's FPU mode, check the records' command words and fall back to plain C for records off a multiple of 8) are **NOT RUN** on a console. No run read the sent bytes back: that is the next spike, tag `sqb11`.

### PVR idle during the send (`sqb5`, `sh4der_pvrx_wait_idle`)

| Stage | Method | Send ms/frame | ns/vertex |
| --- | --- | --- | --- |
| (f) | KOS `pvr_dr_target`/`commit` (SoA) | 2.56 ms | 232 ns |
| (g) | KOS `pvr_dr_target`/`commit` (AoS + `SHZ_PREFETCH`) | 2.54 ms | 231 ns |
| (d) | `shz_dce_sqsend_ground_aos` / `_model_aos` (register SQ, C) | 2.14 ms | 195 ns |
| (h) | `shz_dce_sqsend_ground_fmovd` / `_model_fmovd` (`FSCHG FMOV.D`, the first record kernels; not today's default) | 2.01 ms | 183 ns |
| (e) | Pre-packed 32 B `pvr_vertex_t` via `pvr_prim` (this run's fastest) | 1.85 ms | 168 ns |

### Which kernel each later row ran (`sqb7`, `sqb8`)

- `sqb7` stage 4 ran today's default ground kernel (`shz_dce_sqsend_ground_fmovd_swp`) with `_model_batch_fmovd_swp`, once. Its figures were not written down.
- `sqb8`'s "FMOV.D v2 SWP" rows ran `_ground_fmovd_swp_xmtrx` (the back-bank form, which uses the matrix registers) with `_model_batch_fmovd_swp` (`sqb8_spike.c` lines 318 and 323): 162 ns cold, 159 ns warm. So the default ground kernel has no console figure of its own yet.
- `sqb8`'s "Zen 16B" rows ran `_ground_16b_swp` with `_model_batch_16b_swp_pf2` (lines 342 and 348): 162 / 159 ns.
- These two pairs, 162 ns cold and 159 warm, are the fastest path measured (one console, one run, BUS-056). That is faster than `pvr_prim` of pre-packed records in any run, and it is not a proven floor of the bus.

### Every sqb8 row, cold and warm (`sqb8`, 2026-11-29, one console, one run)

Cold means 352 KB of records; warm means under 14 KB. Figures are ns a vertex, cold / warm. The row set is the one in [BUS-056](../hardware/ledger-bus-dma.md).

| Method | Cold | Warm |
| --- | --- | --- |
| KOS `pvr_dr` | 228 | 191 |
| the C senders | 194 | 180 |
| `_ground_fmovd` + `_model_fmovd` | 182 | 159 |
| `_ground_fmovd_swp_xmtrx` + `_model_batch_fmovd_swp` | 162 | 159 |
| `_ground_16b_swp` + `_model_batch_16b_swp_pf2` | 162 | 159 |
| `shz_sq_memcpy32`, `_xmtrx` and `sq_fast_cpy` of pre-ordered records | 168 | 159 |

The same run, cold only, with one kind of strip at a time (from the run notes that were in the head of `third_party/sh4zam-dce/include/sh4zam_dce/shz_dce_sqsend.h`, kept here and in [the SH4ZAM rule](sh4zam-rule.md) section 5.3; **no ledger row yet**):

- Models alone, 5,000 vertices: `_model_fmovd` 175; `_model_batch_fmovd_swp` 131; `_model_batch_16b_swp` 130 and `_pf2` 130; `shz_sq_memcpy32` of pre-ordered records 144.
- Ground alone, 6,000 vertices: `_ground_fmovd`, `_swp_xmtrx`, `_16b_swp` and `shz_sq_memcpy32` all 189.

### Concurrent PVR render (`sqb1`, `pvr_wait_ready` only — PVR active on bus during submit)

| Stage | Method | Send ms/frame | ns/vertex |
| --- | --- | --- | --- |
| (a) | 8 KB `ta_run` staging (`MOVCA` + out-of-line sink + `pvr_prim` + `OCBI`) | 7.21 ms | 655 ns |
| (b) | Direct register SQ0/SQ1 ping-pong, separate SoA arrays | 2.84 ms | 258 ns |
| (c) | Direct SQ + 32 B / 16 B AoS + `SHZ_PREFETCH` (per-strip call) | 2.72 ms | 248 ns |
| (d) | Inline AoS + `SHZ_PREFETCH` + peeled EOL (`shz_dce_sqsend_*_aos`) | 2.71 ms | 246 ns |
| (e) | Pre-packed 32 B `pvr_vertex_t` via `pvr_prim` (this run's fastest) | 2.70 ms | 245 ns |

Why `pvr_prim` differs between the two runs (`245 ns/v` against `168 ns/v`): `sqb1` used `pvr_wait_ready()` only, so the previous frame's render was still using the Holly bus while the SH-4 sent (DERIVED from the two set-ups, not tested apart). `sqb5` waited for the PVR to be idle. Neither is a floor: `sqb8`'s kernels went to 162 ns cold and 159 warm.

### Checked off the console

Every sender's 32-byte store-queue transfers equal its plain C reference's, word for word, in the queue order, in the SH-4 interpreter (it models the two store queues): `third_party/sh4zam-dce/tests/sh4/sqsend_check.c`, and `sqsendnd_check.c` for a release build (`NDEBUG`), four compiler flag sets each. That run also enters every assembly sender with the FPU in double mode, sends records off a multiple of 8 and on the stack, and fills a buffer through `uint64_t` before a send (the v0.12 bug: GCC dropped that fill at `-O2`). This is an interpreter result, not a console one.

**The plain C path for records off a multiple of 8 (ESTIMATE, not a console run).** The ground's cycles are 2.7 times the assembly's, and a batch's 1.8 to 2.4 times (`third_party/sh4zam-dce/tests/sh4/sqsend_bench.c`). This is the fallback a record takes when it is misaligned, so keep records on a multiple of 32 bytes.

### The console check that comes next (`sqb11`, NOT RUN)

`demo/psm/sqbench/sqb11_spike.c` (build `b2`, built by `build_sqb11.py`) is the test that reads the senders' bytes back on a real console. It boots into itself and ends with result pages; Start on the last page runs it again.

- **Byte check.** After the Tile Accelerator has taken a frame, its vertex buffer in video memory holds what it was sent, in its own form. The spike sends the same ground (6,000 vertices) or models (5,000) once through each sender and once through its plain C reference with `pvr_prim`, reads both vertex buffers back, and compares them word for word. That covers the defaults with the stamp off and on, their plain C path for records 4 bytes off a multiple of 8, every assembly kernel and the 16-byte senders: 24 senders, four frames each. The stamp senders get records whose command word is 0, so a match also shows the stamp works. One control frame changes one vertex and must come out different, or the check could not see a change. The PVR's error counters are read for every frame.
- **Stamp A/B.** It times the same kernels with and without the stamp, and the two defaults, on three sets: a cold scene (the cache flushed every frame), a warm one (under 14 KB, already in the cache) and a tall one (triangles 150 to 200 pixels high, so the Tile Accelerator's sorting is the limit, not the SH-4). If the stamp costs nothing that the run can measure, `SHZ_DCE_SQSEND_STAMP` 1 becomes the default. One console and one run only; nothing from it is kept until its rows are in the hardware ledger.

### 16-bit texture coordinates: checked on the host, on hold

The graphics chip can take a vertex's two texture coordinates in one word, each kept to 8 significant bits (the upper half of a float; from skmp's model of the chip, `third_party/skmp/polly2-rtl`, not a console test). The idea was a ground sender that reads 20 bytes a vertex instead of 32; that gain is an ESTIMATE, nothing was written or timed. `demo/psm/test/psm_uv16_test.c` measured what the closed square's ground would lose (host numbers, DERIVED):

- **Route A's shadow layer: no.** Its coordinates run 0 to 1 and are clamped, so nothing can be taken off them. At a 256 map the worst error is half a texel, which moves a shadow edge 17 to 32 pixels near the eye.
- **The screen's paving: only with one base a frame** (a whole number of repeats taken off at the lattice centre): worst about 3 pixels, mean 0.4, and the picture jumps a little every time the eye crosses a 0.25 m lattice step, which would likely show as a crawl while walking (ESTIMATE, not seen on a console). A base for each block of spokes is finer but cuts the strips: 11 to 23 % more vertices.

Store-queue speed work stopped after `sqb11` by the owner's word, so no sender exists; the test stays so the numbers can be made again.

## Try this first

1. Pack your textured vertices once (or after projection) into a 32-byte-aligned `shz_dce_sqsend_gvtx_t` array with `shz_dce_sqsend_pack_ground`, and untextured vertices into `shz_dce_sqsend_mvtx_t` with `shz_dce_sqsend_pack_model`.
2. Inside `pvr_list_begin(...)` .. `pvr_list_end()`:
   - Send your compiled polygon header with `pvr_prim(&hdr, sizeof hdr)`.
   - Call `uint32_t sq = shz_dce_sqsend_begin();`.
   - Stream strips with `sq = shz_dce_sqsend_ground_aos(sq, row0, row1, cols)` or `sq = shz_dce_sqsend_model_aos(sq, verts, idx, count)` (or single vertices with `shz_dce_sqsend_vtx` / `shz_dce_sqsend_vtx_col`).
   - Two calls take 32-byte records (`shz_dce_sqsend_rec_t`), not the packed 16-byte vertices of step 1, so use them only with records, and with each record's flags word right (see "With the record senders" under Rules to keep it safe):
     - Many strips of one length: `sq = shz_dce_sqsend_model_batch(sq, records, idx, nstrips, slen)` (alias `sh4der_sqsend_model_batch`).
     - One record by hand: `sq = shz_dce_sqsend_rec_put_c(sq, &record, flags)` (alias `sh4der_sqsend_rec_put_c`). It sends `flags` as the first word and the other seven words of the record as they are, then flushes the queue through KallistiOS's `sq_flush`. The record needs to be on a multiple of 4 bytes only.
   - Both aliases exist on a Dreamcast build only. On a host (SH4ZAM's software back end) there is no store-queue sender of any kind, only the packers and the plain-C references (`sh4der_sqsend_*_ref`) that the senders are checked against.
   - Hand the pointer back with `shz_dce_sqsend_end(sq);` before the next `pvr_prim` or `pvr_list_end()`.

## Rules to keep it safe

- **Never call outside `pvr_list_begin()` .. `pvr_list_end()`, and never in a vertex-DMA list.** KallistiOS points the store queues at the Tile Accelerator (the QACR0 and QACR1 registers set to `0x10`, `sq_lock` in `pvr_scene.c`) for a direct list only. In a DMA list the queues still point wherever the last store-queue user left them (a texture upload points them at video memory), and the vertices go there. A debug build checks both registers in `shz_dce_sqsend_begin` (DERIVED from reading KallistiOS; NOT RUN on a console).
- **With the record senders, every record but a strip's last holds `PVR_CMD_VERTEX`.** The default senders send each record's first word as the Tile Accelerator's command. A zeroed buffer's `0` is the command that ends the whole list, so everything after it is lost. A debug build stops on such a word; define `SHZ_DCE_SQSEND_STAMP` 1 to have the senders write the command themselves (its cost is what tag `sqb11` measures).
- **The 16-byte senders leave three of each vertex's eight words as the store queue already holds them** (the queue keeps what was written to it). Each call writes all eight words first, so nothing else may use the store queues during one of their calls (an interrupt handler that does would change those words).
- **Always call `shz_dce_sqsend_end(sq)` before any KallistiOS `pvr_prim` or `pvr_dr_*` call**, so KallistiOS sees the updated SQ ping-pong phase.
- **Keep AoS arrays 32-byte aligned** (`__attribute__((aligned(32)))`) so each `SHZ_PREFETCH` pulls one full textured vertex (or two untextured vertices) with zero cache-line splits.
- **Skip for tiny draws.** A pass that only sends a few quads (for example 4–24 vertices) gains less than 10 microseconds; keep plain `pvr_prim` there.

## Related

- [What do you want to make?](../start-here/what-do-you-want.md)
- [Hardware ledger: bus and DMA](../hardware/ledger-bus-dma.md) (BUS-002, BUS-003)
- [Hardware ledger: SH-4](../hardware/ledger-sh4.md) (SH4-002, SH4-004, SH4-005)
