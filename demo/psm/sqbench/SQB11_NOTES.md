# sqb11 notes: store-queue sender byte check and stamp A/B

Spike: `sqb11_spike.c` (with `sqb11_stamp1.c`, `build_sqb11.py`). Findings in ledger form. A row here is not in the wiki ledger (`wiki/hardware/ledger-bus-dma.md`) until the owner says so; no BUS id is assigned yet.

## Build c1 (one console, one run, 2026-11-30)

| Claim | Status | Source | Test |
|---|---|---|---|
| Every one of the 24 senders' TA vertex buffer equals its C reference's word for word on 4 of 4 frames, no first difference. Checksums are the same across senders: ground 2ab948d5 (320,760 B), models f3cbaddf (152,000 B). The control row (y + 1) differs, so the check sees a change. | MEASURED (2026-11-30, one console, one run, c1) | the owner's four photos of the console screen, pages p1/4 to p4/4 (page CRCs 70e956c6, b82295d6, 489c1d09, 4d732c5b); original file names to be asked of the owner | `sqb11_spike.c`, the byte check stage |
| Verdict FAIL 24 of 24, 13 stages void: every row, the C reference and `pvr_prim` too, raised a TA overflow. | MEASURED (same run) | same photos | `sqb11_spike.c`: `sh4der_pvrx_ta_overflow` per stage |
| Stamp A/B and every ns-per-vertex figure of c1 | VOID: TA overflow in every row; not kept, no figure is quoted from it | same | rerun clean |
| Cause of the overflow: the vertex buffer (512 KB, half a frame each under KallistiOS) and the capture buffer (256 KB) were smaller than the 352 KB cold frame | DERIVED, not run; the c1 page did not say which TA event fired | | c2 prints ISP / STRIP / PARAM / OPB / ERR / QOVF counts |

## Build c2 (changed, NOT RUN, NOT BUILT: no KallistiOS environment in the session that edited it)

- `pvr_init` vertex buffer 512 KB -> 1 MB; capture buffer `VB_WORDS` 256 KB -> 512 KB; the scene's vertex counts unchanged.
- The page shows the TA event counts by kind: per set (timing) and for all kernel stages (byte check).
- `SHZ_DCE_SQSEND_STAMP` stays 0 until a clean run shows the stamp costs nothing.
- No disc until the owner asks for one.
- A compile check from the lead session failed with "build failed (rc 127)": no `sh-elf-gcc` driver was found in the toolchain it used, so the edits are still uncompiled. The check has to be done where the owner's KallistiOS is set up.

## Build c2 result (one console, 3 runs back to back, 2026-11-30)

Source: the owner's video send-test.mkv (in her Videos folder); page CRCs identical across the runs (p1 8831ca26, p2 398a92ed, p3 c08529bf). Read by the lead session from the video.

| Claim | Status | Test |
|---|---|---|
| All 24 senders equal their C reference on 4 of 4 frames, no first difference, 0 stages void. Ground 320,760 B CRC 4f34aac2, models 152,000 B CRC f3cbaddf. The y + 1 control differs (0/4, first difference w40105 43a40000 > 43a48000). | MEASURED (2026-11-30, one console, 3 runs, c2) | `sqb11_spike.c` byte check |
| The only TA events are OPB (object pointer buffer): 75 in the byte stage; 126 cold, 126 warm, 180 tall in the timing stage. ISP, STRIP, PARAM, ERR, QOVF all 0. So the vertex buffer was not the cause of c1's overflow. | MEASURED (same) | per-event counters |
| Stamp minus pass +0 ns per vertex on every set; def1 minus def0 +0 (one -1 warm in one run) | VOID: the OPB overflowed in every timing row | rerun clean |

## Build c3 (compiled and linked by the lead session, NOT RUN: `build/psm_sqbench/psm-sqb11-c3.elf`, 2,568,140 B, sha256 b71ed944edda7fd647452dce24e9523851e479653e176acca768f5105ebc9dc9; not on a disc)

- `pvr_init` `opb_overflow_count` 4 -> 16. Bin memory is bin bytes x tiles x (1 + count), by the formula in a client's comment, not read from KallistiOS here. A clean page shows OPB 0 and no OVF.
- Stamp default stays 0 until that run. No disc until the lead asks.

## Closed (owner's call, 2026-11-30)

sqb11 is stopped: no c3 run, no disc. The c3 ELF and these notes are kept in case it is wanted later.

- Byte equality: MEASURED (all 24 senders equal their C reference on 4 of 4 frames, one console, 2026-11-30, c2, the owner's video as source).
- Timings: VOID (TA OPB overflow in every timing row). No speed gain over `pvr_prim` is proven (the void figures show about 3% cold, 0 warm).
- Stamp default: `SHZ_DCE_SQSEND_STAMP` stays 0.
