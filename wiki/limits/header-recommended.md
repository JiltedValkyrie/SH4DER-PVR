---
title: "Header RECOMMENDED block: the template"
tags: [limits, practice, headers, agents]
updated: 2026-12-06
sources: [wiki/limits/frame-budget.md, wiki/hardware/ledger-pvr.md, wiki/status/maturity.md, README.md, AGENTS.md]
---
# Header RECOMMENDED block: the template

**What you will learn:** what the short block of starting settings at the top of each public header contains, what goes on each of its lines, and the rules for the numbers in it.
**For:** whoever writes or updates a header, and any agent that reads a header before using it.

Developers choose their own settings. The block gives them a place to start, and it points to the wiki for what that start costs on the console and how much of it is proven. A header carries no cost line, no status line and no maturity line, and none of the figures behind them. An agent that opens a header reads the block before it reads the call order.

## The block

The block goes in the header's top comment, after the copyright lines and before the long description. It is at most twelve lines, in plain words.

```
   RECOMMENDED (wiki/limits/header-recommended.md)
   Measurements and recommended settings: wiki/effects/tilecut.md
   Start with: one target pass cut to its own tiles (cw x ch), timed cut and uncut; TILE_CUT_TRIES = 3
   Do:         wait for render done after every cut pass; cut only with every tile table found (PVR-200: one of two cut)
   Do not:     cut while the next scene fills during a render; carry on if tile_cut_end returns bad
               (shut the PVR down and pvr_init again)
```

In this example, "cw x ch" is the cut's width and height in tiles. PVR-200 is a row in the hardware ledger. The second line points to the wiki page for the effect, which is where its costs, its measurements and its status are kept.

## The rules for each line

| Line | What goes in it | Rule |
|---|---|---|
| Measurements and recommended settings | The path of the effect's page in the wiki. | Name the page under `wiki/effects/`. The costs, the figures, the run counts and the status are on that page, never in the header. |
| Start with | The settings a new client starts from: the macro names and their values, a target size, a pool size. | Use the macro's full name (`SH4DER_PL4NAR_REACH`, not `REACH`), and write its value exactly as the macro and the README tuning table give it. If one of the three changes, change all three in the same edit. Write `NAME = value`, never a `#define` line. A reader should never mistake the block for code, and a later parser may not strip comments as `tools/check_tuning.py` does. |
| Do | One or two practices from [frame budget](frame-budget.md) section 3 that apply to this header. | Say what to do, and leave its number and its status to the wiki page that the second line points to. Typical ones: cut a render target pass to its own tiles; give a shadow a maximum distance with a fade; use the cheapest version first; limit per-vertex work to the vertices that need it. |
| Do not | One or two things that break the effect or cost the most. | Take them from the header's own pitfalls, from the call order in AGENTS.md, or from the ledger. |

The wording follows the ledger's rules. Name no game and no engine. Say "we know of no earlier use", never "first". A hang is never tested on the console, so a hang limit is REPORTED or ADVISED only.

## What a header leaves to the wiki

A header carries no cost line, no status line and no maturity line, and no benchmark figures, run counts or console counts. It points to its effect's wiki page instead. The figures and the status change with every console run, and the wiki is where they are kept up to date. The rules that those three lines used to follow now apply to the wiki page that the header points to:

- **Costs.** The SH-4 and PVR time for the stated case, or the bytes where the bytes are the cost. Give only a number the ledger holds, with its row. A number from a related feature (for example a full-screen layer standing in for a glow) is an ESTIMATE, and the page says what it comes from. If there is no number, write "not measured". A MEASURED number and an ESTIMATE never share a figure.
- **Status.** PROVEN or ADVISED, as [frame budget](frame-budget.md) uses them. The page may split the label when the start setting and a cost differ (for example: the mode ADVISED, its cost PROVEN). Write PROVEN only where a MEASURED row backs the start settings. A difference worked out from two MEASURED stage means is DERIVED, and so is a per-vertex cost worked out from a count read in the code: say so. Otherwise write ADVISED, and name the test that would measure it. An emulator result is never MEASURED. Demos and test-disc programs count as clients of the library (decided, [open questions](../open-questions.md) D2), so they do not get a second version number.
- **Maturity.** The part's label and version are on the [maturity](../status/maturity.md) page, and are updated at each re-rank. A header does not list a version.

## Keeping it true

- **After every console run**, the maturity page is re-ranked. That re-rank also checks the RECOMMENDED block of each header whose part it moves: the start settings, and the wiki page that the header points to. The figures, the status and the maturity label are updated on the wiki, not in the header.
- **The tuning tables.** The README has tuning tables that list each header's numeric `SH4DER_*` macros with their values. `tools/check_tuning.py` compares those tables with the macros and reports each problem as DIFFERS, MISSING, STALE or UNREADABLE, with the file and line. `make test` runs it with `--strict` (Makefile:43-44). With `--strict`, every numeric macro must either appear in a table or be on the script's exempt list, or the test suite fails. The script strips comments before it reads the macros, so it never reads the RECOMMENDED block, which is a comment. That is why a person keeps the block's values equal to the macros by hand. For the same reason, never put `#define` text in a block: not for readers, and not for any future parser.
- **The pilot blocks.** Six headers carry the pilot blocks: pl4nar, pool, spark, glow, fakeaf (`include/sh4der_fakeaf.h`) and the tile cut (`include/sh4der_tilecut.h`, tested by `test/tilecut_test.c`, with functions named `sh4der_tilecut_*`). Each block is a comment-only edit. When the pilot was written, the fakeaf header was `demo/psm/fakeaf.h` and the tile cut header was `demo/psm/ao/tile_cut.h`, with functions named `tile_cut_*`; both moved to `include/` on 2026-11-26.
- **A header's own status lines.** A header carries no STATUS line, cost line or maturity line. Where an older header still has one, take it out in the same edit that adds the pointer to the wiki page, and make sure the wiki page says what the line said.

## Example

This is the pilot block for the tile cut header, as it stood then, cut down to the lines a block keeps. The header was `demo/psm/ao/tile_cut.h`; it is now `include/sh4der_tilecut.h`. The costs and the status that the pilot block once carried are kept in the wiki: the tile cut's measured costs are in the hardware ledger (PVR-092, PVR-156, PVR-192 and PVR-205) and on [the tile cut page](../effects/tilecut.md). Treat this example as a template for the shape of a block, not as the header's current text.

```
   RECOMMENDED (wiki/limits/header-recommended.md)
   Start with: one target pass cut to its own tiles (cw x ch), timed cut and uncut; TILE_CUT_TRIES = 3
   Do:         wait for render done after every cut pass; cut only with every tile table found (PVR-200: one of two cut)
   Do not:     cut while the next scene fills during a render; carry on if tile_cut_end returns bad
               (shut the PVR down and pvr_init again)
```

## Car demo headers

[Frame budget](frame-budget.md) section 6 asked for blocks in the car demo's headers. Both blocks are in place, as comment-only edits. Under the rule above, the cost figures and the maturity labels that they carry belong on the wiki, not in the headers.

- **`demo/pl4nar/src/heat.h`** (the street demo's heat haze). Its block was first written in commit 4cb117d. It gave the PVR layer about 0.3 to 0.5 ms (8 % of the screen, scaled from full-screen translucent bilinear layers, PVR-006; ESTIMATE) and named the test: car-tech stage 11 (stage 1 with the heat on STRONG) against stage 1, and the page's "last copy" line. That block labelled the part PROTOTYPE v0.1.
  Version 2 of the heat haze replaces it. Version 2 is in the working tree and is not committed. Its block gives the PVR layer about 0.1 to 0.2 ms (a 256 × 32 pixel window, under 3 % of the screen, scaled the same way from PVR-006; ESTIMATE), 8.5 KB of TA (the tile accelerator, the part of the PVR that takes the triangles), the start values of the smooth wobble (0.7 px up and down, 70 m ahead), and the maturity label "PROTOTYPE v0.2". The [maturity](../status/maturity.md) scale has no such version, because PROTOTYPE is v0.1. The block's proof line still names car-tech stage 11, which has not existed since commit 2a2b3e7. The fly-by stage (heat on, not committed) is the candidate to name instead.
- **`include/sh4der_pl4nar.h`** carries a maturity line ("ALPHA v0.5") that the rule above takes out of headers; the label itself is kept on the maturity page. The rule for clients is decided ([open questions](../open-questions.md) D2).

## Related

- [Frame budget](frame-budget.md): the practices the Do lines come from
- [Recommended limits](recommended-limits.md)
- [Maturity](../status/maturity.md)
- [Hardware ledger](../hardware/README.md)
