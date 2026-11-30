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
