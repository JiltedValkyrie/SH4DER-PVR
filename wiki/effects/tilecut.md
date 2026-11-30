---
title: "Tile-cut pass [tilecut]: a render target through its own tiles"
tags: [effect, tilecut, pvr, render-target]
updated: 2026-11-29
sources: [include/sh4der_tilecut.h, test/tilecut_test.c, README.md "The tilecut pass", AGENTS.md Files, wiki/hardware/ledger-pvr.md]
---
# Tile-cut pass [tilecut]: a render target through its own tiles

**What you will learn:** why a small render target costs the PVR as much as a whole screen under KallistiOS, how the cut ends the tile table after the target's own tiles for one pass, what that saved on a console, and the rules that keep it safe.
**For:** a programmer with a render target pass (a shadow tile, a mirror, a small map) that is smaller than the screen.

> **In plain words.** A picture drawn into memory instead of onto the screen (a render target, such as a small shadow or a mirror) normally costs the console as much as a full screen, because the hardware walks the whole grid of [tiles](../glossary.md), which are 32 by 32-pixel squares. This cut ends that grid after the tiles the small picture covers, for one pass, then puts the grid back. Use it when a small pass is slow, and time it with the cut and without it.

## Try this first

It makes a small render target pass cost what its size costs, not what a full screen costs.

1. At load: `sh4der_tilecut_init(&cut, 20, 15)` for the screen's grid. `cut.need` is `SH4DER_TILECUT_TABLES` = 2, the number of tile tables the console keeps (include/sh4der_tilecut.h:75, 92; ADVISED, README "Tilecut tuning"). A program with one table sets `need` to 1 after init (include/sh4der_tilecut.h:55-56).
2. After each scene's render, until both tables are found: `sh4der_tilecut_find(&cut)`. It needs the Dreamcast build (include/sh4der_tilecut.h:219; ADVISED).
3. Around each small pass: `sh4der_tilecut_begin(&cut, cw, ch)`, the pass, a wait for render done, then `sh4der_tilecut_end(&cut)`. A 128 x 130 target is 4 by 5 tiles. Time the pass cut and uncut first. If `end` returns other than 0, `pvr_shutdown` and then `pvr_init` again (include/sh4der_tilecut.h:6-7, 46-51, 59-60; ADVISED).
4. `SH4DER_TILECUT_TRIES` = 3 read-backs of a restore before `end` reports it bad (include/sh4der_tilecut.h:78; ADVISED, RECOMMENDED line 7).
5. `SH4DER_TILECUT_MAX` = 96 tiles, the most a cut keeps (include/sh4der_tilecut.h:76; ADVISED).

On a console: MEASURED for the PVR time, one console each: 3,312 to 375 us for a 20-tile target (PVR-092), 3,256 to 344 us (PVR-156), and 5,075 to 1,425 us for a 10 x 8-tile target (PVR-205). The page's Open list still has "The refusal when not every table is found, on a console."

Header: [include/sh4der_tilecut.h](../../include/sh4der_tilecut.h). Call order: [Call order](#call-order).

## What it does

KallistiOS renders a render target through the screen's whole tile table: 20 x 15 tiles whatever the target's size, and the PVR's ISP visits every one, about 3.2 ms a pass (PVR-004). `sh4der_tilecut_begin(&cut, cw, ch)` makes each tile table end after the target's cw x ch tiles; `sh4der_tilecut_end` writes every changed word back. Only video memory is written: the header keeps a RAM copy of each table from the moment `sh4der_tilecut_find` takes it. `sh4der_tilecut_begin_cols(&cut, cw)` is the cheapest form: the first cw whole columns, one word written a table.

Header only (`include/sh4der_tilecut.h`); `sh4der_tilecut_find` reads the PVR's region base and is Dreamcast only. Moved from `demo/psm/ao/tile_cut.h` on 2026-11-26 (names `tile_cut_*` became `sh4der_tilecut_*`); the ledger rows before the move name the old path.

Version: ALPHA v0.5 ([maturity](../status/maturity.md)).

## Call order

1. At load: `sh4der_tilecut_init(&cut, 20, 15)` (the screen's tiles; `cut.need` = 2 tables, as KallistiOS has). A program that knows it has one table sets `need` to 1 after the init.
2. After a scene's render, until `cut.n == cut.need`: `sh4der_tilecut_find(&cut)`.
3. Round each target pass: `if (sh4der_tilecut_begin(&cut, cw, ch)) { ... the target's scene, its render, the wait for render done ...; bad = sh4der_tilecut_end(&cut); }`. A 0 from begin means refused, nothing written: the pass runs uncut.
4. If `sh4der_tilecut_end` returns other than 0, the next screen frame would be a corner of the picture: `pvr_shutdown`, then `pvr_init` (it builds the tables anew).

## Cost

| Item | Cost | Status |
|---|---|---|
| PVR, a 20-tile target | 3,312 -> 375 us (Full compare chain [c4], PVR-092) | MEASURED, one console (the header: MEASURED once, as a single last stage of a test program) |
| PVR, Room shading, four ways [ao4], build h's target M | 3,256 -> 344 us (PVR-156) | MEASURED, one console |
| PVR, Glow that meets a wall [d1]'s map, 10 x 8 tiles | 5,075 -> 1,425 us (PVR-205) | MEASURED, one console |
| SH-4 a pass, this form | begin 126 us, end 130 us (PVR-205) | MEASURED, one console |
| SH-4 a pass, columns form | begin 5 us, end 3 us; Wall glow's map 5,075 -> 2,756 us, the frame 1,904 us shorter (PVR-205) | MEASURED, one console |
| The frame, Glow that meets a wall | 1,869 us shorter, back to 60 Hz (PVR-205); it came to rest on the 16.6 ms of the display, so the gain may be larger | MEASURED, one run |
| Status words in the header | The PVR saving PROVEN (four runs, three programs; also route A at 128 and 256). The frame gain PROVEN in one test alone (one run, held at 60 Hz). Elsewhere ADVISED: the street demo lost 3.05 ms with one table of two cut (PVR-200) | the header's words |
| Route A's test, sleeping waits | The frame stalled from 16.6 to 20.0 ms. The cause, two sleeping render-done waits on 10 ms scheduler ticks, is from reading KallistiOS's source, to be tested | MEASURED (the stall); cause DERIVED. Run: [route A pass](psm-route-a.md) (build ra2) |
| The first form (both tables read every cut) | begin 3,930 us, more than the PVR time it saved (PVR-192) | MEASURED; that form is gone |
| RAM | 14,400 B in the struct (two tables' copies) | FACT (the header's arrays) |
| VRAM | 0 (KallistiOS's tables rewritten in place) | FACT |

## Recommended limits

- Start with one target pass cut to its own tiles, timed cut and uncut; `SH4DER_TILECUT_TRIES` = 3 (the header's RECOMMENDED block).
- Cut only with every table found. With one of two found, the street demo's mirror pass ran uncut every second frame and the frame was 3.05 ms slower (PVR-200). The refusal that enforces this has not run on a console: ADVISED.
- At most `SH4DER_TILECUT_MAX` (96) tiles in a cut.

## Tuning

See `README.md` "Tilecut tuning": `SH4DER_TILECUT_TABLES`, `_MAX`, `_TILES`, `_TRIES`, `_VERIFY`.

## Pitfalls

- No render that reads the table may run while it is cut. A program that waits for render done after every target pass holds this; one that fills the next scene while the last still renders does not, and that would want a change inside KallistiOS, which this header is not.
- The table layout is read from KallistiOS's `pvr_buffers.c` at one commit; check it against the current master before relying on a newer KallistiOS (the header's THE TABLE note).
- The TA does not read the table, only the ISP: a scene being filled is not disturbed.

## Open

- The refusal when not every table is found, on a console.
- Single-table per-table state (`sh4der_tilecut_begin_one_at`, `_end_one`, `_other`, `_active`, host tested in `test/tilecut_test.c`): holding the cut on a pass's own table while the screen uses the other, NOT RUN on a console. Holding requires the pass to be every second render (a third render per frame, such as a mirror pass, puts another scene through the held table every other frame); if release is forgotten before a no-pass frame, the screen renders through the cut table so only the pass's few tiles are drawn and the rest of that buffer is stale.
- The mirror pass in the street demo: the cut with both tables found (PVR-200 had one).
- Whether the mirror pass walks the screen's tile table at all (Q97, X43).

## Related

- pvrx (`include/sh4der_pvrx.h`, no page yet): the other layer over KallistiOS's PVR driver
- [Planar reflection](pl4nar.md), [Sun shadow map](psm.md): render target passes it can cut
- [Frame budget](../limits/frame-budget.md)
- [Header RECOMMENDED block](../limits/header-recommended.md)
- [Ledger: PVR](../hardware/ledger-pvr.md): PVR-092, PVR-156, PVR-192, PVR-200, PVR-205
