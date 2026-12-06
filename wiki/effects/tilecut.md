---
title: "Tile-cut pass [tilecut]: how to cut a small target's tiles"
tags: [effect, tilecut, pvr, render-target]
updated: 2026-12-06
sources: [include/sh4der_tilecut.h, src/sh4der_psm_a.c, test/tilecut_test.c, README.md "The tilecut pass (a render target through its own tiles)", README.md "Tilecut tuning", README.md "The psm route A pass", AGENTS.md Files]
---
# Tile-cut pass [tilecut]: how to cut a small target's tiles

**What you will learn:** why a small render target makes the PVR walk a whole screen's worth of tiles, how to end the tile table after the target's own tiles for one pass and put it back, the two ways to cut (all tables, or one table held), and the rules that keep it safe.
**For:** a programmer with a render target pass (a shadow map, a mirror, a small buffer) that is smaller than the screen.

> **In plain words.** A picture drawn into memory instead of onto the screen, a render target, still makes the graphics chip walk the screen's whole grid of [tiles](../glossary.md). A tile is 32 by 32 pixels. The cut shortens that grid for one pass. It ends the list of tiles after the ones the small picture covers, lets the pass draw, and then writes the full list back. Use it when a small pass is slow. Time the pass with the cut and without it, and keep the cut only if it is faster in your program.

## Try this first

Cut the tile list to the target's tiles for one pass, then put it back.

1. At load, after `pvr_init`: `sh4der_tilecut_init(&cut, 20, 15);` for the screen's tile grid. `cut.need` becomes 2 (`SH4DER_TILECUT_TABLES`): one table for each of the two tile tables KallistiOS keeps. A program that knows it has one table sets `cut.need = 1` after the init.
2. Each frame until `cut.n == cut.need`: after a scene's render, call `sh4der_tilecut_find(&cut);`. It takes the table the last render used. Dreamcast only.
3. Around each small pass, after `sh4der_pvrx_wait_idle();`, call `sh4der_tilecut_begin(&cut, cw, ch);`. A 128 x 128 target is 4 x 4 tiles.
4. When the pass has finished rendering, after `sh4der_pvrx_wait_idle();`, call `sh4der_tilecut_end(&cut);`. A return of 0 means every word is back.
5. If `end` returns anything other than 0, shut the PVR down and `pvr_init` again.
6. Defaults: `SH4DER_TILECUT_MAX` 96 tiles a cut, and `SH4DER_TILECUT_TRIES` 3 read-backs of a restore.

Choosing an effect: [What do you want?](../start-here/what-do-you-want.md). Tools and safety: [Tools and safety](../start-here/genre-tools-and-safety.md). Header: [sh4der_tilecut.h](../../include/sh4der_tilecut.h).

## What it does

KallistiOS renders every render target through the screen's tile table: 20 x 15 tiles, whatever the target's size. The PVR visits every tile, so a small target makes it walk as many tiles as a full screen.

`sh4der_tilecut_begin(&cut, cw, ch)` ends each tile table after the target's first `cw` x `ch` tiles. The pass then renders through those tiles only. `sh4der_tilecut_end(&cut)` writes every changed word back.

- **RAM copy.** The header keeps a copy of each table, taken when `find` takes it. A cut writes only video memory. The copy is what gets written back.
- **Whole columns.** `sh4der_tilecut_begin_cols(&cut, cw)` cuts the first `cw` columns of the screen, every row. It writes one word a table. It cuts more tiles than a small target needs, which is fine.
- **Rows left out.** A program that compacts its tile table to rows `row0` to `row0 + th - 1` calls `sh4der_tilecut_init_rows(&cut, tw, th, row0)`. Then `sh4der_tilecut_begin_at(&cut, cw, ch, ry)` cuts a block whose top row is `ry`. The target must then be drawn at y = 32 x `ry`. Route A's pass does this with `cfg.row`.
- **One table held.** `sh4der_tilecut_begin_one_at`, `_begin_one`, `_begin_one_cols` and `_end_one` cut one table and leave the other alone. `sh4der_tilecut_active()` gives the table the render in flight uses. `sh4der_tilecut_index(&cut, t)` gives a table's number, `sh4der_tilecut_other(&cut, t)` the other table's number, and `sh4der_tilecut_is_cut_at(&cut, k, cw, ch, ry)` says whether table `k` is cut to that block. See the next section.
- **Reset.** `sh4der_tilecut_reset(&cut)` forgets the tables and any cut. Call it after the PVR is started again, then `find` takes the new tables.
- **Check.** `sh4der_tilecut_check(&cut)` reads every word of every table against the RAM copy. Use it at load or in a pause, not in a frame.

Memory: about 14.4 KB in the struct, for the two RAM copies (14,400 bytes). No video memory of its own: it rewrites KallistiOS's tables in place.

The header is header-only. `sh4der_tilecut_find` and `sh4der_tilecut_active` read the PVR's ISP tile-matrix address register (`PVR_ISP_TILEMAT_ADDR`), so they exist only in the Dreamcast build.

## Two ways to cut

| Mode | Calls | Use it when | Rules |
|---|---|---|---|
| All tables, for one pass | `begin`, `begin_at`, `begin_cols`, `end` | The default. One target pass per frame. Route A's `SH4DER_PSM_A_CUT_PASS`. | Wait for render done after the pass and before `end`. Wait before `begin` as well, if an earlier render may still read the tables. |
| One table, held | `sh4der_tilecut_begin_one_at` (or `sh4der_tilecut_begin_one`, `sh4der_tilecut_begin_one_cols`), `sh4der_tilecut_end_one`, `sh4der_tilecut_active()`, `sh4der_tilecut_index(&cut, t)`, `sh4der_tilecut_other(&cut, t)` | Exactly one pass and one screen scene each frame. KallistiOS swaps tile tables at every render, so the pass always lands on the same table. Route A's `SH4DER_PSM_A_CUT_HOLD`. | Release before any frame with no pass, before another scene uses the pass's table, at exit, and before `pvr_shutdown`. Do not use it with a third render in the frame. |

The rules for the held mode, and what goes wrong when a release is forgotten, are on [Moving shadows drawn by the PVR [psm_a]](psm-route-a.md#the-tile-cut-modes). That page states the same rules.

## How to add it

### At load, after `pvr_init`

1. `sh4der_pvrx_wait_hook(1);`. Turn it on after every `pvr_init`. The waits below then wake at once, and every scene must end through `sh4der_pvrx_scene_finish()`. See [PVR extras [pvrx]](pvrx.md).
2. `sh4der_tilecut_init(&cut, 20, 15);` for the screen's tiles. If the tile table is compacted, use `sh4der_tilecut_init_rows(&cut, 20, rows, row0)`. If the program has one table, set `cut.need = 1`.

### Each frame

3. Until `cut.n == cut.need`: after a scene's render, `sh4der_tilecut_find(&cut);`.
4. Before a pass: `sh4der_pvrx_wait_idle();`. No earlier render may still read the tables. Then `ok = sh4der_tilecut_begin(&cut, cw, ch);`. A 0 means it was refused and nothing was written. The pass then runs uncut.
5. Draw the target's scene, and end it with `sh4der_pvrx_scene_finish()` while the wait hook is on.
6. `sh4der_pvrx_wait_idle();`, then `sh4der_tilecut_end(&cut)`. A non-zero return means the words did not come back: restart the PVR (below).

### On a PVR restart

After `pvr_shutdown` and `pvr_init`, the tile tables are new and may have moved. Call `sh4der_tilecut_reset(&cut)`, then `find` again after the next render.

### Code sketch

```c
#include <kos.h>
#include "sh4der_tilecut.h"
#include "sh4der_pvrx.h"

static sh4der_tilecut_t cut;

void tilecut_load(void) {                     /* after pvr_init */
    sh4der_pvrx_wait_hook(1);
    sh4der_tilecut_init(&cut, 20, 15);        /* the screen's tiles; cut.need is 2 */
}

void tilecut_learn(void) {                    /* after a scene's render, each frame until found */
    if (cut.n < cut.need) sh4der_tilecut_find(&cut);
}

/* One small target pass of cw x ch tiles (a 128 x 128 target is 4 x 4). */
void tilecut_pass(unsigned cw, unsigned ch) {
    sh4der_pvrx_wait_idle();                  /* no earlier render may still read the tables */
    (void)sh4der_tilecut_begin(&cut, cw, ch);  /* 0: refused, nothing written: the pass runs uncut */
    /* the target's scene, drawn inside its tiles and ended with sh4der_pvrx_scene_finish() */
    sh4der_pvrx_wait_idle();                  /* the pass has rendered: put the tables back */
    if (sh4der_tilecut_end(&cut)) {
        /* words still wrong: pvr_shutdown(), pvr_init(...), sh4der_pvrx_wait_hook(1),
           then sh4der_tilecut_reset(&cut) */
    }
}
```

`sh4der_tilecut_end` returns 0 when nothing is cut, so calling it after a refused begin is safe.

## Settings that matter

| Macro | Default | What it does |
|---|---|---|
| `SH4DER_TILECUT_TABLES` | 2 | Tile tables KallistiOS keeps: two, one of them a TA buffer. |
| `SH4DER_TILECUT_MAX` | 96 | The most tiles a block cut keeps (`sh4der_tilecut_begin`, `_begin_at`, `_begin_one_at`); a bigger one is refused. The column cuts (`_begin_cols`, `_begin_one_cols`) are not checked against it. |
| `SH4DER_TILECUT_TILES` | 300 | The most tiles in one table (20 x 15): the size of each RAM copy. |
| `SH4DER_TILECUT_TRIES` | 3 | Read-backs of a restore before `end` reports it as bad. |
| `SH4DER_TILECUT_VERIFY` | 8 | Ends that read their restore back. After those, the restore is written and trusted. |

## Pitfalls

- **No render may read a table while it is cut.** Wait for render done after every pass that cuts. End the cut before any other scene uses the tables.
- **Cut only with every table found.** `begin` refuses while `cut.n` is below `cut.need`. The header notes that with only one of two tables found, passes through the other table ran uncut on some frames.
- **Keep the target inside its tiles.** The target's scene must stay inside the cut block. With `begin_at`, the scene is drawn from y = 32 x `ry`.
- **Refusals return 0 and write nothing.** `begin` refuses when the cut is larger than the table or than `SH4DER_TILECUT_MAX`, when a table's first or last entry does not read as KallistiOS lays it out, when a cut is already on, or when not every table is found. The pass then runs uncut.
- **A bad end.** If `end` returns anything other than 0, the screen's next frame would show a corner of the picture. Shut the PVR down, `pvr_init` again, and `sh4der_tilecut_reset`.
- **The table layout is KallistiOS's.** The header checks the layout that KallistiOS's `pvr_init_tile_matrix` (in `pvr_buffers.c`) builds, at the KallistiOS commit the header names. Check it against a newer KallistiOS before you rely on one.
- **The TA does not read the table.** Only the ISP does. A scene being filled is not disturbed. The rule is about renders that read the table.
- **A missed release in held mode.** The screen then renders through the cut table: only the pass's tiles are drawn, and the rest of the picture is stale.
- **Dreamcast only.** `sh4der_tilecut_find` and `sh4der_tilecut_active` do not exist in a host build.

## Related

- [Moving shadows drawn by the PVR [psm_a]](psm-route-a.md): the route A pass, its tile cut modes, and the held-cut rules.
- [Sun shadow map [psm]](psm.md): the shadow map overview. Route B draws no render target, so it has no cut.
- [PVR extras [pvrx]](pvrx.md): the waits and the scene end this page uses.
- [Tools and safety guide](../start-here/genre-tools-and-safety.md).
