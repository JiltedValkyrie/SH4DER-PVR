---
title: "Tile-cut pass [tilecut]: how to cut a small target's tiles"
tags: [effect, tilecut, pvr, render-target]
updated: 2026-12-06
sources: [include/sh4der_tilecut.h, src/sh4der_psm_a.c, test/tilecut_test.c, README.md "The tilecut pass (a render target through its own tiles)", README.md "Tilecut tuning", README.md "The psm route A pass", AGENTS.md Files]
---
# Tile-cut pass [tilecut]: how to cut a small target's tiles

**What you will learn:** what a tile table is and why a small render target makes the PVR walk a whole screen's worth of tiles, how to shorten the table to the target's own tiles for one pass and then put it back, the two ways to do this, and the rules that keep it safe.
**For:** a programmer with a render target pass (a shadow map, a mirror, a small buffer) that is smaller than the screen.

> **In plain words.** A render target is a picture drawn into memory instead of onto the screen. Even so, the graphics chip (the PVR) walks the screen's whole grid of [tiles](../glossary.md) for it. A tile is 32 by 32 pixels. The chip keeps a tile table, which is a list with one entry for each tile on the screen, and it walks that list for every render. Cutting the table means ending the list early, after the tiles that the small picture covers, so the chip visits only those tiles. The pass draws, and then the full list is written back. Use the cut when a small pass is slow. Time the pass with the cut and without it, and keep the cut only if it is faster in your program.

## Try this first

Cut the tile list to the target's tiles for one pass, then put it back.

1. At load, after `pvr_init`, call `sh4der_tilecut_init(&cut, 20, 15);` to set up the screen's tile grid. It also sets `cut.need` to 2 (`SH4DER_TILECUT_TABLES`), one for each of the two tile tables KallistiOS keeps. A program that knows it has only one table sets `cut.need = 1` after the init.
2. Each frame until `cut.n` equals `cut.need`, call `sh4der_tilecut_find(&cut);` after a scene's render. It takes the table that the last render used. This call exists only in the Dreamcast build.
3. Before each small pass, call `sh4der_pvrx_wait_idle();` and then `sh4der_tilecut_begin(&cut, cw, ch);`. Here `cw` and `ch` are the target's width and height in tiles. A 128 x 128 target is 4 x 4 tiles.
4. When the pass has finished rendering, wait with `sh4der_pvrx_wait_idle();`, then call `sh4der_tilecut_end(&cut);`. A return of 0 means every word went back.
5. If `end` returns anything other than 0, shut the PVR down and call `pvr_init` again.
6. The header's defaults: `SH4DER_TILECUT_MAX` is 96, the most tiles one block cut may keep. `SH4DER_TILECUT_TRIES` is 3, the number of read-backs of a restore before `end` reports it as bad.

Choosing an effect: [What do you want?](../start-here/what-do-you-want.md). Tools and safety: [Tools and safety](../start-here/genre-tools-and-safety.md). Header: [sh4der_tilecut.h](../../include/sh4der_tilecut.h).

## What it does

KallistiOS (the Dreamcast's system library) renders every render target through the screen's tile table, which has 20 x 15 tiles, whatever the target's size. The PVR visits every tile in that table, so a small target makes the chip walk as many tiles as a full screen would.

`sh4der_tilecut_begin(&cut, cw, ch)` ends each tile table after the target's first `cw` x `ch` tiles, so the pass renders through those tiles only. `sh4der_tilecut_end(&cut)` writes back every word it changed.

- **A copy in RAM.** When `find` takes a table, the header keeps a copy of it in main memory (RAM). A cut writes only to video memory, which is the graphics chip's own memory. Putting the table back copies from the RAM copy.
- **Whole columns.** `sh4der_tilecut_begin_cols(&cut, cw)` cuts the first `cw` columns of the screen, in every row. It writes one word to each table. It cuts more tiles than a small target needs, which is fine.
- **Rows left out.** Some programs keep only some of the rows of their tile table, so the table is compacted to rows `row0` to `row0 + th - 1`. Such a program calls `sh4der_tilecut_init_rows(&cut, tw, th, row0)`. Then `sh4der_tilecut_begin_at(&cut, cw, ch, ry)` cuts a block whose top row is `ry`. The target must then be drawn from pixel row 32 x `ry`, because each tile row is 32 pixels. The moving-shadow pass, [route A](psm-route-a.md), sets this row with its `cfg.row` setting. That is the tile row where the pass starts, counted from the top of the screen, and it is 0 on an ordinary screen.
- **One table held.** `sh4der_tilecut_begin_one_at`, `sh4der_tilecut_begin_one`, `sh4der_tilecut_begin_one_cols` and `sh4der_tilecut_end_one` cut one table and leave the other one alone. `sh4der_tilecut_active()` returns the table that the render in progress is using. `sh4der_tilecut_index(&cut, t)` gives the number of a table, and `sh4der_tilecut_other(&cut, t)` gives the number of the other table. `sh4der_tilecut_is_cut_at(&cut, k, cw, ch, ry)` says whether table `k` is cut to that block. The next section explains when to use this mode.
- **Reset.** `sh4der_tilecut_reset(&cut)` forgets the tables and any cut in progress. Call it after the PVR has been started again. Then `find` takes the new tables.
- **Check.** `sh4der_tilecut_check(&cut)` reads every word of every table and compares it with the RAM copy. Call it at load or during a pause, never in a frame.

Memory: the struct takes about 14.4 KB (14,400 bytes), for the two RAM copies. It uses no video memory of its own, because it rewrites KallistiOS's tables in place.

The library is header-only: all of its code is in the header file, with no separate source file. `sh4der_tilecut_find` and `sh4der_tilecut_active` read the PVR's register that holds the address of its tile table (`PVR_ISP_TILEMAT_ADDR`), so they exist only in the Dreamcast build.

## Two ways to cut

| Mode | Calls | Use it when | Rules |
|---|---|---|---|
| All tables, for one pass | `sh4der_tilecut_begin`, `sh4der_tilecut_begin_at`, `sh4der_tilecut_begin_cols`, `sh4der_tilecut_end` | The default. The program draws one small pass each frame. This is the moving-shadow pass's `SH4DER_PSM_A_CUT_PASS` mode. | Wait for render done after the pass and before `end`. Also wait before `begin`, if an earlier render might still be reading the tables. |
| One table, held | `sh4der_tilecut_begin_one_at` (or `sh4der_tilecut_begin_one`, `sh4der_tilecut_begin_one_cols`), `sh4der_tilecut_end_one`, `sh4der_tilecut_active()`, `sh4der_tilecut_index(&cut, t)`, `sh4der_tilecut_other(&cut, t)` | Only when every frame has exactly two renders: the pass, then the screen, and nothing else. KallistiOS swaps tile tables at every render, so the pass always lands on the same table, and that table stays cut from frame to frame. This is the moving-shadow pass's `SH4DER_PSM_A_CUT_HOLD` mode. | Release the held table (put it back) before any frame with no pass, before another scene uses the pass's table, at exit, and before `pvr_shutdown`. Do not use it with a third render in the frame. |

The rules for the held mode, and what goes wrong when the release is forgotten, are on [Moving shadows drawn by the PVR [psm_a]](psm-route-a.md#the-tile-cut-modes). That page states the same rules.

## How to add it

### At load, after `pvr_init`

1. Call `sh4der_pvrx_wait_hook(1);` after every `pvr_init`. This turns on the wait hook, a switch in the pvrx layer, which is the library's extra code over the PVR driver ([PVR extras [pvrx]](pvrx.md)). With the hook on, a program's wait for the PVR to finish drawing wakes as soon as the drawing is done. Every scene must then end through `sh4der_pvrx_scene_finish()`, which counts the scene for that wait.
2. Call `sh4der_tilecut_init(&cut, 20, 15);` for the screen's tiles. If the program keeps only some rows of its tile table, call `sh4der_tilecut_init_rows(&cut, 20, rows, row0)` instead, where `rows` is how many rows are kept and `row0` is the first of them. If the program has only one table, set `cut.need = 1`.

### Each frame

3. Until `cut.n` equals `cut.need`, call `sh4der_tilecut_find(&cut);` after a scene's render. `cut.n` is the number of tile tables found so far, and `cut.need` is the number the cut waits for (step 1 sets it to 2).
4. Before a pass, call `sh4der_pvrx_wait_idle();`. No earlier render may still be reading the tables. Then call `ok = sh4der_tilecut_begin(&cut, cw, ch);`. A 0 means the cut was refused and nothing was written. The pass then runs uncut, with all of its tiles.
5. Draw the target's scene, then end it with `sh4der_pvrx_scene_finish()` (the wait hook is on).
6. Wait with `sh4der_pvrx_wait_idle();`, then call `sh4der_tilecut_end(&cut)`. A return that is not 0 means the words did not all go back. Restart the PVR (see below).

### On a PVR restart

After `pvr_shutdown` and `pvr_init`, the tile tables are new and may have moved. Call `sh4der_tilecut_reset(&cut)`, then call `find` again after the next render.

### Code sketch

```c
#include <kos.h>
#include "sh4der_tilecut.h"
#include "sh4der_pvrx.h"

static sh4der_tilecut_t cut;

void tilecut_load(void) {                     /* after pvr_init */
    sh4der_pvrx_wait_hook(1);
    sh4der_tilecut_init(&cut, 20, 15);        /* the screen's tiles; this sets cut.need to 2 */
}

void tilecut_learn(void) {                    /* after a scene's render, each frame until found */
    if (cut.n < cut.need) sh4der_tilecut_find(&cut);
}

/* One pass through a small target that is cw x ch tiles (a 128 x 128 target is 4 x 4 tiles). */
void tilecut_pass(unsigned cw, unsigned ch) {
    sh4der_pvrx_wait_idle();                  /* no earlier render may still read the tables */
    (void)sh4der_tilecut_begin(&cut, cw, ch);  /* 0: the cut was refused and nothing was written, so the pass runs uncut */
    /* the target's scene, drawn inside its tiles and ended with sh4der_pvrx_scene_finish() */
    sh4der_pvrx_wait_idle();                  /* the pass has rendered: put the tables back */
    if (sh4der_tilecut_end(&cut)) {
        /* the words did not all go back: restart the PVR (pvr_shutdown(), pvr_init(...),
           sh4der_pvrx_wait_hook(1)), then call sh4der_tilecut_reset(&cut) */
    }
}
```

`sh4der_tilecut_end` returns 0 when nothing is cut, so it is safe to call it after a refused `begin`.

## Settings that matter

| Macro | Default | What it does |
|---|---|---|
| `SH4DER_TILECUT_TABLES` | 2 | How many tile tables KallistiOS keeps: two. One of them is a TA buffer (the TA is the part of the PVR that takes in polygons). |
| `SH4DER_TILECUT_MAX` | 96 | The most tiles one block cut may keep (`sh4der_tilecut_begin`, `sh4der_tilecut_begin_at` and `sh4der_tilecut_begin_one_at`). A bigger block is refused. The column cuts (`sh4der_tilecut_begin_cols` and `sh4der_tilecut_begin_one_cols`) are not checked against it. |
| `SH4DER_TILECUT_TILES` | 300 | The most tiles in one table (20 x 15). This sets the size of each RAM copy. |
| `SH4DER_TILECUT_TRIES` | 3 | How many read-backs of a restore happen before `end` reports it as bad. |
| `SH4DER_TILECUT_VERIFY` | 8 | How many `end` calls read their restore back. After those, a restore is written and trusted without a read-back. |

## Pitfalls

- **No render may read a table while it is cut.** Wait for the render to finish after every pass that cuts. End the cut before any other scene uses the tables.
- **Cut only when every table is found.** `begin` refuses while `cut.n` is below `cut.need`. The header notes that when only one of the two tables had been found, passes that used the other table ran uncut on some frames.
- **Keep the target inside its tiles.** The target's scene must stay inside the cut block. With `sh4der_tilecut_begin_at`, draw the scene from pixel row 32 x `ry`.
- **A refused cut returns 0 and writes nothing.** `begin` refuses when the cut is larger than the table or than `SH4DER_TILECUT_MAX`, when a table's first or last entry does not look the way KallistiOS lays it out, when a cut is already on, or when not every table is found. The pass then runs uncut.
- **A bad end.** If `end` returns anything other than 0, the screen's next frame would show a corner of the picture. Shut the PVR down, call `pvr_init` again, and call `sh4der_tilecut_reset`.
- **The table layout belongs to KallistiOS.** The header checks the layout that KallistiOS's `pvr_init_tile_matrix` (in `pvr_buffers.c`) builds, as it was at the KallistiOS commit the header names. Check that layout against a newer KallistiOS before you rely on it.
- **The TA does not read the table.** Only the ISP (the stage of the PVR that decides which polygon is visible at each pixel) reads it. A scene that is being filled is not disturbed. The rule is about renders that read the table.
- **A missed release in held mode.** The screen then renders through the cut table. Only the pass's tiles are drawn, and the rest of the picture is stale (out of date).
- **Dreamcast only.** `sh4der_tilecut_find` and `sh4der_tilecut_active` do not exist in a host build (a test program built for a PC).

## Related

- [Moving shadows drawn by the PVR [psm_a]](psm-route-a.md): the moving-shadow pass (route A), its tile cut modes, and the rules for the held cut.
- [Sun shadow map [psm]](psm.md): the shadow map overview. Route B, the other method there, has the SH-4 (the main processor) draw its shadow map into RAM (main memory). It does not use a render target, so it makes no cut.
- [PVR extras [pvrx]](pvrx.md): the render waits and the scene ends this page uses.
- [Tools and safety guide](../start-here/genre-tools-and-safety.md).
