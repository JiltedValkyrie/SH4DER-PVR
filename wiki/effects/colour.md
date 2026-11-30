---
title: "Ground colours [colour]: a vertex's colour from two small tables, the output written a whole line at a time"
tags: [effect, colour, routine, cache, prototype]
updated: 2026-11-29
sources: [include/sh4der_colour.h, test/colour_test.c, third_party/sh4zam-dce/include/sh4zam_dce/shz_dce_colour.h, demo/psm/psm_scene.h (PSM_COLOUR_GROUND), demo/psm/test/psm_colour_test.c, README.md "The colour helper"]
---
# Ground colours [colour]: a vertex's colour from two small tables, the output written a whole line at a time

**What you will learn:** how the shadow demo colours thousands of ground vertices a frame from two small tables, why writing the colours a whole cache line at a time helps, and what has and has not been proven.
**For:** a programmer who colours a lot of lit vertices every frame from a shadow byte and a baked occlusion byte.

> **In plain words.** Each ground corner has two numbers from 0 to 255: how open it is to the sky (its baked occlusion) and how much sun reaches it (its shadow). Its colour is one table's colour for the first number plus another table's colour for the second. That part is simple. The trick is in the writing: the SH-4 normally reads a piece of memory before it writes over it. This helper tells it "this whole piece is new" (an instruction called MOVCA), so it skips the read. The colours are exactly the same as before.

## Try this first

1. Keep your output array on 32 bytes (`__attribute__((aligned(32)))`), so each 8 colours fill one cache line. ADVISED (header "Do").
2. Make the two 256-entry tables when the light changes: the ambient part by the occlusion byte, the sun part by the shadow byte. ADVISED.
3. Each frame: `sh4der_colour_ground(out, ao, lit, lut_a, lut_s, n)`. ADVISED.
4. In the shadow demo it is `PSM_COLOUR_GROUND` (`colour_opt` 4), on in the short run with `build.py --cground` or `--t14-all` (README "The shadow demo's cache layout, sphere cull, raster split and ground colour (t14)"). NOT RUN on a console.

Header: [include/sh4der_colour.h](../../include/sh4der_colour.h). It has no tuning macros.

## What it looks like

Nothing changes on the screen: the same colours to the byte (`demo/psm/test/psm_colour_test.c`, 5,141 ground vertices on both routes; `test/colour_test.c`).

## What it does

- **The ground.** colour = `lut_a[ao] + lut_s[lit]`, each channel held at 255. Under SH4ZAM it is SH4ZAM-DCE's `shz_dce_colour_ground` (Tanaka-san's): every whole 8-colour line of the output is taken with MOVCA and the next bytes are prefetched. The ends that do not fill a line are plain writes.
- **A model palette.** `sh4der_colour_pal_build` makes one 8-byte entry a palette colour (64 entries are 512 bytes), and `sh4der_colour_models` colours a run of model vertices from it. Its colours are within 2 of 255 a channel of the exact sum, not the same bytes as two tables (`test/colour_test.c`: worst 2). It was tried for the shadow demo and dropped (lead, 2026-11-28).

Version: PROTOTYPE v0.1, host tested.

## Call order

1. When the light changes: the two tables (or the palette with `sh4der_colour_pal_build`).
2. Each frame, after the shadow bytes are made: `sh4der_colour_ground` (or `sh4der_colour_models`).
3. Send the colours with the vertices.

## Cost

| Item | Cost | Status |
|---|---|---|
| RAM | the caller's tables (2 x 1 KB) or palette (512 B); no state | as stated (header) |
| CPU, the ground form | about 9 % faster than the plain loop | REPORTED (Tanaka-san's spike demo/psm/sqbench/sqcol_spike.c, as the lead gives it, 2026-11-28; no ledger row yet) |
| In the shadow demo | not measured | NOT RUN |
| VRAM | 0 | |

## Kernel figures in the header

The header of the SH4ZAM-DCE kernel [`shz_dce_colour_ground`] (`third_party/sh4zam-dce/include/sh4zam_dce/shz_dce_colour.h`, lines 39-44) gives the figures below. They are not in the ledger yet. Each row copies the header's own status word.

| Figure, as the header gives it | Status word | Console and date | Ledger row |
|---|---|---|---|
| Ground colours, 3,000 vertices: 540 -> 490 us, "9% faster", kept | REPORTED (the kernel header calls it MEASURED, one console, one run, operand cache cold, 2026-11-28; the weaker word stands until a ledger row exists) | Tanaka-san's spike | no ledger row yet |
| The model LUT form with a 256-byte pad, PREF and MOVCA, 4,000 vertices: 1,690 -> 1,590 us, "6% faster", kept in the caller | MEASURED | Same run, 2026-11-28 | no ledger row yet |
| The model palette [`shz_dce_colour_models`], 512-byte palette, 4,000 vertices: 1,730 us, "NO GAIN" (about 70 CPU cycles a vertex lost to scalar multiplies, stalls and branches) | MEASURED for the 1,730 us. The "about 70 CPU cycles" has no status word of its own | Same run, 2026-11-28 | no ledger row yet |
| Writing without MOVCA reads each cold 32-byte line first: "2x DRAM traffic" (line 16) | no status word; a reasoning figure, not a run | none | none |

The header gives no baseline for the 9% and 6% gains. The Cost table's "than the plain loop" is this page's own wording. The palette was dropped for the town, as the Cost section and the header both say.

## Recommended limits

- Align the output on 32 bytes, or the line writes are not used (the plain loop runs instead).
- Status ADVISED. To prove it: the short run with `--cground` and without, on a console.

## Pitfalls

- MOVCA takes a whole line without reading it. The helper only does that for lines it then fills completely; do not copy the trick into a loop that writes part of a line.
- The model palette does not give the same bytes as two tables. Do not swap one for the other where a test pins the bytes.

## Open

- What it saves in the shadow demo (the short run, NOT RUN).

## Related

- [Off-screen skip [viewcull]](viewcull.md), [Sun shadow map [psm]](psm.md), [Small world [world bound]](../methods/small-world.md), [Tools and safety guide](../start-here/genre-tools-and-safety.md)
