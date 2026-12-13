---
title: "Ledger: buses, DMA and the TA send"
tags: [hardware, ledger, bus, dma]
updated: 2026-11-26
sources: [demo/psm/OFFLOAD_PLAN.md, demo/psm/PVR_FEATURES.md]
---
# Ledger: buses, DMA and the TA send

**What you will learn:** how fast data moves between main RAM, video memory, the tile accelerator and sound RAM, and how much of the SH-4 each route leaves free.
**For:** a programmer sending vertices, uploading textures or reading a render back.

Each row is one fact; the status legend is in [STRUCTURE.md](../STRUCTURE.md). Runs h1 and h2 and spikes s2 and s3 are described in the [SH-4 ledger](ledger-sh4.md). All are one console, one run.

## Sending vertices to the TA

The [TA](../glossary.md) takes 32-byte vertices from the SH-4.

| ID | Claim | Status | Evidence | Source | Test | Used by |
|---|---|---|---|---|---|---|
| BUS-001 | `pvr_prim` one vertex at a time: 260 ns a vertex, 122.8 MB/s (h2); 264 ns (h1). | MEASURED | h1, h2 | — | bench h1, h2 | every draw |
| BUS-002 | KOS direct render one vertex at a time: 258 ns a vertex. | MEASURED | h1 | — | bench h1 | every draw |
| BUS-003 | One store-queue run (`pvr_sq_load` or `shz_sq_memcpy32`): 142 ns a vertex, 223.9 MB/s (h2); 144 ns (h1). The two routines match to a microsecond. | MEASURED | h1, h2 | — | bench h1, h2 | warp, prepared vertex buffers |
| BUS-004 | The warp's pixelate pass (1,200 vertices) gained from runs: 241 ns a vertex against 366 (290 against 440 us). Its mesh (2,460 vertices, 82 a call) lost: 973 ns against 914 (2,394 against 2,250 us), 6 % slower; why is OPEN. `src/sh4der_warp.c:50-71` now defaults the mesh to `pvr_prim` and the pixelate pass to runs. | MEASURED | h2 test 7 | — | bench h2 | [Screen Distortion](../effects/warp.md) |
| BUS-005 | 28,699 vertices would take 4.1 ms in one store-queue run against 7.5 ms one at a time. | ESTIMATE (arithmetic on BUS-001 and BUS-003) | — | — | bench B0 (town view, both ways) | budgets |
| BUS-006 | The TA's own DMA vertex mode. | OPEN | never measured | — | — | — |

### The direct store-queue senders (spike runs, 11,000 vertices a frame)

One console (Holly 2.42), one run each, `demo/psm/sqbench/`; 11,000 vertices = 6,000 textured ground + 5,000 untextured model strip vertices in 530 strips. All three ran the v0.12 senders: the v0.13 senders (`ksma_sqsend.h`, the FPSCR entry, the flags check, the record-type alignment) are NOT RUN on a console. Figures are from the head comment of `ksma_sqsend.h`; the `sqb11` byte check is MEASURED (one console, 2026-11-30, video: all 24 senders' bytes equal those of their plain-code versions) and its timings are VOID (the TA's OPB overflowed). 168 ns is the fastest path measured, not a proven bus floor.

| ID | Claim | Status | Evidence | Source | Test | Used by |
|---|---|---|---|---|---|---|
| BUS-054 | With the PVR rendering during the send, an 8 KB `ta_run` staging buffer (`MOVCA` + out-of-line sink + `pvr_prim` + `OCBI`) costs 655 ns a vertex; the C senders `ksma_sqsend_ground_aos` / `_model_aos` 246; `pvr_prim` of pre-packed records 245. | MEASURED (2026-11-28, one console, one run) | result pages of tag sqb1 | `ksma_sqsend.h` head, "Console runs" | `demo/psm/sqbench/sqbench_spike.c` (sqb1) | [direct store-queue submit](../methods/sq-vertex-submit.md); `include/sh4der_sqsend.h` |
| BUS-055 | With the PVR idle, KallistiOS `pvr_dr` costs 231 to 232 ns a vertex; the C senders 195; `ksma_sqsend_ground_fmovd` / `_model_fmovd` 183; `pvr_prim` of pre-packed records 168. | MEASURED (2026-11-28, one console, one run) | result pages of tag sqb5 | `ksma_sqsend.h` head, "Console runs" | `demo/psm/sqbench/` (sqb5) | [direct store-queue submit](../methods/sq-vertex-submit.md) |
| BUS-056 | Cold (352 KB of records) / warm (under 14 KB), ns a vertex: KallistiOS `pvr_dr` 228 / 191; the C senders 194 / 180; `_ground_fmovd` + `_model_fmovd` 182 / 159; `_ground_fmovd_swp_xmtrx` + `_model_batch_fmovd_swp` 162 / 159; `_ground_16b_swp` + `_model_batch_16b_swp_pf2` 162 / 159; `shz_sq_memcpy32` and `sq_fast_cpy` of pre-ordered records 168 / 159. The ground kernel was the back-bank `_swp_xmtrx`, not today's default `_swp`: the default ground has no console figure of its own. | MEASURED (2026-11-29, one console, one run) | result pages of tag sqb8 | `ksma_sqsend.h` head, "Console runs" | `demo/psm/sqbench/sqb8_spike.c` (suite bench 17) | [direct store-queue submit](../methods/sq-vertex-submit.md) |

`pvr_prim` of pre-packed records ranges 168 to 260 ns across runs (BUS-001, BUS-054, BUS-055): a gap smaller than that between figures of different runs is not a result; only a same-run comparison counts.

## Uploads to video memory

| ID | Claim | Status | Evidence | Source | Test | Used by |
|---|---|---|---|---|---|---|
| BUS-010 | 32 KB upload: store queue 146 MB/s (h1, `pvr_txr_load` 145.5 in h2; `shz_sq_memcpy32` 110.1, one sample, not explained); channel 2 DMA 335 MB/s (h1, set-up included). | MEASURED | h1, h2 | — | bench | textures |
| BUS-011 | 512 KB upload: store queue 216-224 MB/s; channel 2 DMA 498 MB/s. | MEASURED | h1, h2 | — | bench | textures |
| BUS-012 | Sega gives 702.6 MB/s for ch2 DMA to the TA FIFO (64-bit area) and 84 MB/s for the store queue. Our store queue beat Sega's figure. | FACT (Sega's table) | Sega SH4 access table | `PVR_FEATURES.md:187` | — | — |

## PVR-DMA: video memory back to RAM

PVR-DMA is Holly's own DMA block (registers at 0x005F7C00), not KOS's channel 2 DMA.

| ID | Claim | Status | Evidence | Source | Test | Used by |
|---|---|---|---|---|---|---|
| BUS-020 | PVR-DMA copies video memory → RAM with SB_PDDIR = 1. It works through both the 64-bit (0x04…) and 32-bit (0x05…) areas, with 0 bytes wrong in 512 KB. | MEASURED | spike s2, 2026-11-24 | — | spike s2 | route AB |
| BUS-021 | Rate ended by its interrupt: 32 KB 869 us (37.6 MB/s), 128 KB 3,461 us (37.8), 512 KB 13,742 us (38.1). | MEASURED | h2 | — | bench h2 | route AB |
| BUS-050 | In spike Full compare chain [c4]'s program, 512 KB by its interrupt took 14,510 us (36.1 MB/s), copy right: 5 % slower than h2's 13,742 us. The second Full compare chain run gave 14,516 us (BUS-051), so within Full compare chain it repeats; the gap to h2 is between two programs. | MEASURED | Full compare chain, 2026-11-25, one console, photo `logs/benchmarks/c4e/PXL_20261125_074541020.jpg` | — | repeat both in one image | route AB |
| BUS-051 | Full compare chain test 7, second run, PVR-DMA from video memory, every copy right. 128 KB: 4,009 us with its end polled each 1 ms, 3,526 us polled each 250 us, 3,630 us by interrupt (37.2 and 36.1 MB/s for the last two). 512 KB: 14,028 us, 13,852 us, and 14,516 us by interrupt (37.4, 37.8, 36.1 MB/s). A polled time is rounded up to the next poll, so the 1 ms line (32.7 MB/s) is a bound, not a rate. The interrupt route was the slowest of the three at 512 KB, so polling is not what held h1's rate down (that reading stays withdrawn). Rates here are bytes / us, MB = 10^6 bytes. | MEASURED (one run; 512 KB by interrupt two runs with BUS-050) | Full compare chain second run, pages 5, 6, one console, 2026-11-25 | — | Full compare chain test 7 | route AB |
| BUS-052 | Measured edges and punch-through route [c4b] test 7, PVR-DMA from video memory, every copy right. 128 KB: 4,011 us polled each 1 ms (32.6 MB/s), 3,537 us each 250 us (37.0), 3,388 us by interrupt (38.6). 512 KB: 14,040 us (37.3), 14,148 us (37.0), 13,478 us by interrupt (38.9). The polled times repeat BUS-051 within 0.3 % at 128 KB and 2 % at 512 KB; the interrupt route moved 7 % between runs, fastest here and slowest in c4. | MEASURED | Measured edges and punch-through route `logs/benchmarks/c4b/PXL_20261125_134813979.jpg`, `134817460` | — | — | route AB |
| BUS-053 | **Copy video memory to RAM [pvr-dma], build pd-c (suite 7 [s7]), every copy right:** 524,288 bytes written with `pvr_txr_load`, 0 wrong by DMA through 0x04, 0 wrong through 0x05 (against the CPU's read at 0xA5). Best of 3, us and MB/s, 32 KB / 128 KB / 512 KB: **04 polled 1,279 (24.4) / 4,914 (25.4) / 19,645 (25.4)**; 05 polled 1,264 (24.7) / 4,925 (25.3) / 19,563 (25.5); **04 by interrupt 915 (34.1) / 3,420 (36.5) / 13,778 (36.2)**; memcpy from 0xA4 and 0xA5 7.2 MB/s; `shz` 32-byte RAM copy 121.1 to 121.6 MB/s. Another run, not a correction: by interrupt 36.2 MB/s at 512 KB against 37.6 to 38.9 in h2, Measured edges and punch-through route (BUS-021, BUS-052) and 36.1 in Full compare chain (BUS-050). **Polled it is 25.4 MB/s, against 35.5 polled all the time in h1 (BUS-022) and 32.6 to 37.3 polled each 1 ms or 250 us (BUS-051, BUS-052): about 30 % slower.** Why is OPEN (Q92). Registers as written: SB_PDSTAP 0427A920, SB_PDSTAR 0C0CBCC0, SB_PDLEN 00080000, SB_PDAPRO 6702007F. | MEASURED (one run, one console); the comparison DERIVED | Video copy, page 1 `s7.mkv` 09:04.8 (8764f1ac), graph 09:19.5 (7603aefe) | `demo/psm/ao/pd_spike.c:210-245` | Q92 | route AB; Glow that meets a wall [d1]'s fetch (PVR-163) |
| BUS-057 | A PVR-DMA abort (SB_PDST = 0 and SB_PDEN = 0 written while a copy still runs) does not reliably halt that copy. The channel still read busy right after the abort 5 times in round 1 and 346 times in round 5, and one read inside a scene found it busy. | MEASURED (one console, one run) | Run 2026-12-12, one console; video `2026-12-12 14-27-49.mkv`, round 1 at about 0:06-0:10 and round 5 at about 4:16-4:30 | `demo/dmaq/dmaq_spike.c` (the abort path, removed in fbea5b8) | dq6 spike, "still busy after a stop" | PVR DMA transfer queue (it waits for a running copy and never aborts it) |
| BUS-058 | The PVR DMA transfer queue's final build (dq9) moved 1,500 copies, up and down, with 0 wrong words and every copy done. The channel never read busy inside a scene. Uploads ran through the queue's start call; the blocking `sh4der_pvrx_vram_upload` has not run on a console. The shutdown change in fbea5b8 came after dq9 and has not run on a console. | MEASURED (one console, one run) | Run 2026-12-12, one console; three result-page photos, 2026-12-12, no file names | `demo/dmaq/dmaq_spike.c`, `src/sh4der_dmaq.c` (build dq9) | dq9 spike | PVR DMA transfer queue (wiki/effects/dmaq.md) |
| BUS-059 | The PVR DMA transfer queue's build dq10 (from 2e128b0, with the shutdown change) passed on one console: 1,500 of 1,500 copies, 0 wrong words, 0 jobs failed, 0 refused, 0 pieces overdue, and the channel never read busy inside a scene. The channel was given back at the round's end after 0 ms, so the release path ran; the path where a copy is still running at shutdown did not run. Up 334,336 KB in 13,464 ms (24 KB per ms); down 334,336 KB in 9,348 ms (35 KB per ms); 83,584 pieces of up to 8 KB. Scene begins that found a piece running: 1,468, 203,176 us in all (138 us each on average), the longest 2,771 us (dq9: 383 us). | MEASURED (one console, one run) | Run 2026-12-13, one console; two result-page photos, 2026-12-13, no file names | `demo/dmaq/dmaq_spike.c`, `src/sh4der_dmaq.c` (build dq10, 2e128b0) | dq10 spike | PVR DMA transfer queue (wiki/effects/dmaq.md) |
| BUS-060 | A GD-ROM read hung while the PVR DMA transfer queue was copying: KallistiOS's `cdrom_read_sectors_dma_irq` waited without a limit for its DMA to end. During a load no scene runs, so the queue's gate stayed open and its pieces ran beside the read. Suspected cause, not shown: the GD-ROM's DMA (G1) and PVR-DMA both run through SH-4 DMAC channel 0 in DDT mode. Holly's other DMAs (G2, maple) use the same channel and normally take turns, so the shared channel may not be the whole cause. | REPORTED (one game build, one console) | A game's build b5, 2026-12-13, as reported to this project; no log | `src/sh4der_dmaq.c` | the game's load with every GD-ROM read bracketed by `sh4der_dmaq_pause` and `sh4der_dmaq_resume` | PVR DMA transfer queue (wiki/effects/dmaq.md, the pause) |
| BUS-022 | Polling its status all the time costs about 7 % (14,775 us for 512 KB, h1). s2/s3's 35.4-35.9 MB/s were polled. | MEASURED | h1, s2, s3 | — | — | — |
| BUS-023 | One h1 run beside a loop that missed the cache took 9,595 us (54.6 MB/s). Seen once; why is not known. The earlier reading "the real rate is 55 MB/s" is withdrawn. | MEASURED once; cause OPEN | h1 | — | repeat that run | — |
| BUS-024 | Sega gives 51.4 MB/s ("simulation optimum") and documents only SB_PDDIR = 0. | DISPUTED (Sega's document against our console) | Sega SH4 access table p. 2; SysArc §2.6.9 | `PVR_FEATURES.md:141` | — | — |
| BUS-025 | Against the best SH-4 reads: the uncached SH-4 is 5.0 times slower; the 16-bit loop 10.1 times; the cached `shz_memcpy32` the same within 2 % (with the invalidate). | MEASURED | h2 | — | bench h2 | [SH-4 ledger](ledger-sh4.md) |
| BUS-026 | PVR-DMA's end interrupt is ISTNRM bit 11 (event 0x000b). KOS has no name for it; KOS's `ASIC_EVT_PVR_DMA` (0x0013) is the ch2 DMA's. | FACT (KOS `asic.h`) + REPORTED (emulator, not evidence, for the bit) | our spike Full compare chain uses 0x000b | — | — | route AB |
| BUS-027 | KOS's `pvr_dma.c` has no download; SB_PDDIR is never written. | FACT | KOS source | — | — | — |
| BUS-028 | DMAOR reads 0x8201 as the boot ROM left it; CHCR0 reads 0x000853C3 (burst bit set). | MEASURED | s2, h1 | — | — | — |
| BUS-029 | Can PVR-DMA and ch2 DMA run at the same time? | OPEN | s2 worked with the boot DMAOR and no channel set-up of ours | — | run both at once | — |

## SH-4 DMAC channels 1 and 3 (RAM to RAM)

| ID | Claim | Status | Evidence | Source | Test | Used by |
|---|---|---|---|---|---|---|
| BUS-030 | Burst, 512 KB: ch1 4,339 us (120.8 MB/s), ch3 4,328 us (121.1). Cycle steal: ch1 5,445 us (96.2), ch3 5,428 us (96.5). | MEASURED | h1 | — | bench h1 | big copies |
| BUS-031 | **A burst holds the SH-4 for the whole copy.** The call that starts it came back after 4,325 us, with the copy all but done. | MEASURED | h2 | — | bench h2 | — |
| BUS-032 | Cycle steal gave the call back after 537 us, finished 4,236 us later, and left a register loop 84 % of its speed (h2). In h1, 90 % for a register loop and 45 % for a loop that missed the cache. | MEASURED | h1, h2 | — | bench | background copies |
| BUS-033 | A PVR render of 8 layers does not slow the SH-4 (99-100 % of both loops). | MEASURED | h1 | — | bench h1 | — |
| BUS-061 | No vertices, one copy at a time, KB per ms at 8 KB and 32 KB pieces: PVR-DMA up 29.1 and 29.4, down 36.7 and 37.1; DMAC channel 1 up 71.6 and 72.5, down 37.3 and 37.6; DMAC channel 3 up 71.4 and 72.3, down 37.4 and 36.8. DMAC uploads run about 2.5 times faster than PVR-DMA uploads; downloads are about the same on every route. | MEASURED (one console, two runs; the same numbers both times) | Run 2026-12-13, one console; video `dmach6.mkv` | `demo/dmach/dmach_spike.c`, build dmach6 (SHA256 164738ba...) | dmach6 spike, the rows with no load | PVR DMA transfer queue (wiki/effects/dmaq.md); channel choice (not yet decided) |
| BUS-062 | Burst mode on channel 1 gives no gain: KB per ms up 71.9 and 72.2, down 38.6 and 38.6, against 71.6 / 72.5 and 37.3 / 37.6 in cycle steal (no vertices). | MEASURED (one console, two runs; the same numbers both times) | Run 2026-12-13, one console; video `dmach6.mkv` | `demo/dmach/dmach_spike.c`, build dmach6 (SHA256 164738ba...) | dmach6 spike, "CH1 burst" row | channel choice (not yet decided) |
| BUS-063 | Channel 1 and PVR-DMA at once, no vertices: the wall-clock rate for both together was 47.7, 40.9, 49.5 and 40.9 KB per ms (up 8 KB, down 8 KB, up 32 KB, down 32 KB). Each way's own rate was 65.6, 28.9, 67.0 and 28.4 for channel 1, and 25.2, 21.7, 25.5 and 21.1 for PVR-DMA. Running both at once did not add the two rates together. | MEASURED (one console, two runs; the same numbers both times) | Run 2026-12-13, one console; video `dmach6.mkv` | `demo/dmach/dmach_spike.c`, build dmach6 (SHA256 164738ba...) | dmach6 spike, "CH1+PVR" row | PVR DMA transfer queue (wiki/effects/dmaq.md) |
| BUS-064 | With 12,288 vertices a frame and copies after the scene's finish, KB per ms at 8 KB and 32 KB: PVR-DMA up 23.0 and 21.7, down 27.2 and 28.2; channel 1 up 44.3 and 45.1, down 25.8 and 27.5; channel 3 up 44.3 and 45.1, down 26.1 and 26.8. | MEASURED (one console, two runs; the same numbers both times) | Run 2026-12-13, one console; video `dmach6.mkv` | `demo/dmach/dmach_spike.c`, build dmach6 (SHA256 164738ba...) | dmach6 spike, the "verts" rows | PVR DMA transfer queue (wiki/effects/dmaq.md) |
| BUS-065 | OVERLAP rows (copies started inside the scene while the vertices are sent), DMAC channels only: KB per ms up 53.7 and 56.5, down 29.4 and 31.1 on channel 1; up 53.5 and 56.0, down 29.4 and 31.0 on channel 3. Reads inside a scene that found a copy running: 0 at 8 KB and about 140 at 32 KB. The tile accelerator did not run out of room, and neither run hung. | MEASURED (one console, two runs; the same numbers both times) | Run 2026-12-13, one console; video `dmach6.mkv` | `demo/dmach/dmach_spike.c`, build dmach6 (SHA256 164738ba...) | dmach6 spike, the OVERLAP rows | PVR DMA transfer queue (its gate keeps copies out of scenes); not used in any game |
| BUS-066 | The dmach6 spike passed on two runs: 0 wrong words in 264 textures checked, 40 of 40 rows ran, channels 1 and 3 restored after the round, channel 2 not touched, and every route used the 64-bit window (0x04000000). | MEASURED (one console, two runs; the same numbers both times) | Run 2026-12-13, one console; video `dmach6.mkv` | `demo/dmach/dmach_spike.c`, build dmach6 (SHA256 164738ba...) | dmach6 spike | the DMA channel choice |
| BUS-067 | The PVR DMA transfer queue on DMAC channel 3 (dq11), both directions, passed on two runs: 1,500 of 1,500 copies, 0 wrong words, 0 jobs failed, 0 channel-busy reads inside a scene, 0 pieces overdue, 0 address errors, and the channel given back after 0 ms. The TA did not run out of room. | MEASURED (one console, two runs; the same numbers both times) | Run 2026-12-13, one console; video `dq11.mkv` | `demo/dmaq/dmaq_spike.c`, `src/sh4der_dmaq.c` (build dq11) | dq11 spike | PVR DMA transfer queue (channel 3) |
| BUS-068 | The queue on DMAC channel 3 (dq11) copied at 64 and 63 KB per ms up and 31 and 31 KB per ms down, in two runs. The same spike on PVR-DMA (dq10) copied at 24 KB per ms up and 35 KB per ms down. | MEASURED (one console, two runs) | Run 2026-12-13, one console; video `dq11.mkv` | `demo/dmaq/dmaq_spike.c`, `src/sh4der_dmaq.c` (builds dq11 and dq10) | dq11 and dq10 spikes | PVR DMA transfer queue (channel 3, ch3 decision) |
| BUS-069 | In dq11, 440 and 458 scene begins found a piece running, for 53,656 and 54,468 us in all (about 120 us each), the longest 286 and 281 us. In dq10 (PVR-DMA), 1,468 begins waited 138 us each on average, the longest 2,771 us. | MEASURED (one console, two runs) | Run 2026-12-13, one console; video `dq11.mkv`, `dq10` run 2026-12-13 | `demo/dmaq/dmaq_spike.c` | dq11 and dq10 spikes | PVR DMA transfer queue (wiki/effects/dmaq.md) |
| BUS-070 | In dq11, 560 and 578 frames took 20,978 and 21,130 ms, about 37 ms a frame, with the longest SH-4 frame at 85,146 and 87,621 us. The PVR render averaged 10,145 and 10,005 us, the longest 22,006 and 22,008 us. In dq10 (PVR-DMA), 1,588 frames took 29,737 ms, about 19 ms a frame, the longest SH-4 frame 28,155 us, and the render averaged 8,011 us, the longest 24,507 us. | MEASURED (one console, two runs) | Run 2026-12-13, one console; video `dq11.mkv`, `dq10` run 2026-12-13 | `demo/dmaq/dmaq_spike.c` | dq11 and dq10 spikes | PVR DMA transfer queue (wiki/effects/dmaq.md) |
| BUS-071 | In dq11, the TA's bin pool events were 60 in the quiet frames, and 220 and 229 in the copying scenes (440 and 458 scenes). The TA did not run out of room in either run. | MEASURED (one console, two runs) | Run 2026-12-13, one console; video `dq11.mkv` | `demo/dmaq/dmaq_spike.c` | dq11 spike, its TA lines | PVR DMA transfer queue (wiki/effects/dmaq.md) |

## G2 bus and sound RAM

Details are in the [AICA ledger](ledger-aica.md).

![The sound chip as an offload unit: the SH-4 reaches sound RAM, the ARM7DI, the DSP and the 64 voices only over the G2 bus, measured on one console at 5.7 MB/s in and 4.9 to 5.0 MB/s back (also 5.0 MB/s straight to texture memory), so a 32 KB map costs about 6.5 ms back (ESTIMATE); only rare, small jobs fit: the ARM's timer A as a pacing clock (S2), ADPCM storage for smooth bulk tables (S3), a muted DSP blur in the background (S1, rests on Q59) and the plan's ground-shadow rebake, while ARM wait states (Q28), multiply timing (Q29), the muted DSP (Q59) and the ring base step (Q60) are OPEN.](../images/aica-offload.svg)

| ID | Claim | Status | Evidence | Source | Test | Used by |
|---|---|---|---|---|---|---|
| BUS-040 | G2 DMA: 5.7 MB/s to sound RAM, 5.0 MB/s back, from 4 KB to 512 KB, with the SH-4 at 98-100 %. | MEASURED | h2 | — | bench h2 | sound RAM as storage |
| BUS-041 | Sega gives 11.3 and 14.4 MB/s for AICA DMA ("simulation optimums"), about twice what our console did. | DISPUTED (Sega against our console) | Sega SH4 access table | OFFLOAD_PLAN.md:45 | — | — |
| BUS-042 | The G2 bus is 16 bits at 25 MHz, a 50 MB/s ceiling. | FACT | SysArc §1.3 | OFFLOAD_PLAN.md:46 | — | — |
| BUS-043 | An SH-4 read of the AICA can take 16 us with the CPU bus, root bus and G2 bus all stopped. At most 8 writes in a row, then wait. | FACT | SysArc §4.2.2.3 | OFFLOAD_PLAN.md:49-50 | — | drivers |
| BUS-044 | All DMAs steal cycles. | FACT | SysArc §2.6.1 | OFFLOAD_PLAN.md:53 | — | — |
| BUS-045 | Some hardware revisions lock up when a G2 DMA is requested too soon after the last; Maple and AICA share G2 and can time each other out. | REPORTED (a 2007 kernel mailing-list thread), DISPUTED by another developer | — | OFFLOAD_PLAN.md:54-56 | — | — |

## Open

BUS-053: why pd-c's polled copy ran at 25 MB/s (Q92).

BUS-059: why one scene begin waited 2,771 us when the longest wait in dq9 was 383 us. An 8 KB piece takes about 0.3 ms at the measured rates, so the wait came either from one piece that ran far slower than that, or from time the waiting code did not run. The code allows at most 50 us over the channel's real end, and interrupts cannot lengthen it.

BUS-060: whether a PVR-DMA copy beside a GD-ROM read is what hangs the read, and why: the shared DMAC channel 0, or the disc read's end event.

BUS-070: why a frame with the queue on channel 3 takes about twice as long as with PVR-DMA (37 ms against 19 ms), when the scene begins wait only about 0.1 ms a frame. The copies do not run during a scene's vertex sends, so the cost is elsewhere in the frame.

Also in [open-questions.md](../open-questions.md): BUS-006, BUS-023, BUS-029, and the warp mesh's slower run (BUS-004).
