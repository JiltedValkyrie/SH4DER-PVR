---
title: Research notes
tags: [research]
updated: 2026-12-06
sources: [demo/psm/*.md]
---
# Research notes

**What you will learn:** what each research note in `demo/psm/` is for and what it settled, so you can find the right one.
**For:** anyone continuing the research, and agents that need the full write-up behind a ledger row.

The notes stay in `demo/psm/`; this page is the index to them. The measured numbers from them are copied into the [hardware ledger](../hardware/README.md), which is the project's record of facts about the console.

A few words used in the tables below:

- **PVR** is the Dreamcast's graphics chip. **SH-4** is its main processor.
- A **spike** is a small, one-off test program.
- A **host test** is a test that runs on an ordinary computer instead of on the console.
- **ESTIMATE**, **OPEN**, **MEASURED** and the other status words are explained in the [status legend](../STRUCTURE.md#status-legend). Briefly, ESTIMATE is our own arithmetic or model, OPEN means nobody knows yet, and MEASURED means we ran it on a real console.

## Notes kept in `demo/psm/`

| Note | Date | What it settled |
|---|---|---|
| `demo/psm/bench/NOTES.md` | 2026-11-25 | Two benchmark programs for the chips, h1 and h2. They measured the cache, vertex transforms, memory copies, sending vertices to the tile accelerator (TA, the part of the PVR that takes in triangles), texture uploads, the PVR's fill rate, DMA transfers (copies the hardware does by itself) and the G2 bus (the bus the SH-4 uses to reach the sound chip). The second program (h2) corrects how the first (h1) placed its buffers. |
| `demo/psm/compare/NOTES.md` | 2026-11-25 | Four spikes run on a console: Compare by blending [c1], Bump unit as a subtract [c3b], Full compare chain [c4], and Measured edges and punch-through route [c4b]. The note records the design of the Full compare chain, its two runs (a live view, and a tile stage with all six result pages), and what the console said against the model. It also records the measured window edges, the placing fix, the frame waits and the punch-through mask route of Measured edges and punch-through route (`:413-463`). |
| `demo/psm/bench/RAY1_RESULTS_cortana.md`, `RAY1_RESULTS_junior.md` | 2026-11-25 | Run one of the ray bench, Ray bench, run one [ray1], read from its photos. It overturned the thesis's claim P1, found P2 mixed, and left P9 standing. It also covers the transform with 1/w, the operand-cache RAM (OC-RAM) and the clock lines that were flagged. Ledger rows SH4-051 to SH4-055. |
| `demo/psm/bench/RAY2_RESULTS_cortana.md`, `RAY2_RESULTS_junior.md` | 2026-11-25 | The repeat run of the ray bench, Ray bench, repeat and clock [ray2], read from its photos. The repeat confirmed the P1 line, a 47 us cold start for P2 again, P9 at 137.80, h3, and the OC-RAM verdict. It also confirmed that the KallistiOS nanosecond clock reloads in steps of 2.5 ms, and timed the ray-triangle test (33.16 cycles when prepared for one direction, 62.49 for any direction). Ledger rows SH4-056 to SH4-066. |
| `demo/psm/ROUTE_AB_NOTES.md` | 2026-11-24 | Whether route AB is feasible: a PVR-DMA download, exact codes, held pixels and dither. |
| `demo/psm/PVR_FEATURES.md` | not dated | An index of the PVR's per-pixel operations, ranked ideas for depth compares, Sega's list of bugs, and known problems in KallistiOS (KOS, the open-source Dreamcast development library). |
| `demo/psm/POLLY2_NOTES.md` | 2026-11-25 | Rules read from skmp's model of the PowerVR2 and from his console tests (cited, nothing copied), and a check of the Full compare chain against them. |
| `demo/psm/ARM7_TOOLCHAIN_NOTES.md` | 2026-11-25 | The sound chip's processor is an ARMv3, which a modern GCC cannot target. The note also records how KOS builds code for it. |
| `demo/psm/OFFLOAD_PLAN.md` | 2026-11-25 | Which idle chips could take over some work. Its figures for sound RAM speed are Sega's, and they are about twice as hopeful as what we measured (AICA-024). |
| `demo/psm/SHZ_TRIG_PROBE.md` | 2026-11-25 | How accurate SH4ZAM's trigonometry is when run on a host computer. It was written for a report to SH4ZAM's authors. |
| `demo/psm/THESIS_SH4_SHADOWS.md` | 2026-11-25 draft | The idea of keeping each vertex's sun visibility cached. See [the thesis](../shadows/thesis.md). |
| `demo/psm/GPU_GEMS_NOTES.md` | 2026-11-25 | A reading list of 17 GPU Gems chapters, and what each would need here. |
| `demo/psm/PRIOR_ART.md` | not dated | What earlier consoles and games are documented to have done for shadows. It also gives safe wording for claims. |
| `demo/psm/LATEGEN_NOTES.md` | not dated | What gives a late-generation console look on hardware like this: baked vertex light (lighting worked out ahead of time and stored in each vertex's colour), table fog (the PVR's lookup-table fog) and detail textures. |
| `demo/psm/TOWN_STORY.md`, `TOWN_MOCKUP.md`, `TOWN_LOOK.md` | not dated | The town scene: its setting, layout and budgets, the findings from its mockup, and the look it aims for. See [scenes](../limits/scenes.md). |
| `demo/psm/DC_MOCKUP.md` | not dated | How the field scene's disc is laid out, and its cost label and controls. |
| `demo/psm/CREDITS.md` | not dated | Credits for the CC0 art and for the sources of the techniques. |
| `demo/psm/RECIPES_NOTES.md` | 2026-11-25 | Recipes for crude programmable shading out of the PVR's fixed units. Each recipe lists its settings, the SH-4 maths, the evidence and a host test. It builds on the two idea pages below. Nothing is built or run. |
| `demo/psm/BUMP_REVIEW_NOTES.md` | 2026-11-25 | Could `sh4der_normalmap.h` use Bump unit as a subtract and the measured level table of the Full compare chain? Not directly: from version 0.14 on, that header does not use the bump unit. |
| `demo/psm/town_ray_data.h` (made by `demo/psm/tools/town_ray_data.c`) | 2026-11-25 | Generated data for the thesis's ray bench (its claims P1, P2 and P9): the static town's 64 × 64 height grid of 1.5 m cells, the block maxima, the overhangs, and the twelve movers with their shadow runs at 14:00 and 16:00. A host tool makes it, and it changes nothing in the town. |

## Pages written here

These are research ideas. Nothing on them is built.

| Page | Date | What it covers |
|---|---|---|
| [Depth shading ideas](depth-shading-ideas.md) | 2026-11-25 | The inputs a material needs, mapped onto the PVR's parts. Where a depth compare on the PVR could fill a gap. The most useful ideas, and the ideas that fit in one spike. All ESTIMATE or OPEN. |
| [The sound chip as a precompute unit](sound-chip-precompute.md) | 2026-11-25 | The AICA (the sound chip) manual read against the offload plan. It covers the sound chip's ARM timers, the rules of its DSP (its built-in signal processor) and its voices, and gives nine ideas with verdicts. The manual confirms the plan: only rare, small jobs pay off across the G2 bus. ESTIMATE / OPEN. |
| [Tricks from after and around the PVR](post-pvr-tricks.md) | 2026-11-25 | 21 graphics techniques from 2003 to 2010 and 18 fixed-function console tricks, each mapped to the PVR with its ledger costs and a host test. A key to what each PVR building block costs, then the most useful ideas and the craziest. ESTIMATE / OPEN. |
| [Ray uses beyond shadows](ray-uses.md) | 2026-11-25 | What the town's grid rays can do besides sun shadows: occluded sound, a reverb probe, AI sight, camera collision and picking, projectiles, culling, ground probes and wind shelter. For each use: the rays per frame, the cycle cost from the measured ledger rows (SH4-052, SH4-053 and SH4-055), what the sound chip side needs, and a test. A game frame running a set of them adds up to about 0.25 ms. DERIVED / ESTIMATE. |
| [PVR bugs as features](pvr-bugs-as-features.md) | 2026-11-25 | Every bug in Sega's list of bugs in the Holly chip (the PVR's chip family; SysArc §9, pp.402-407), in our words. For each: which chip revisions it touches, whether it touches a console of the 2.4 class, and a use for it or a safe spike. Cross-checked against our own ledger rows: PVR-021 is not the Sega bug CORE 10/11/15 on a 2.x revision, and PVR-063 read back correctly. The console's own revision is OPEN until a read at boot. FACT (for the marks) / ESTIMATE / OPEN. |
| [GPU Gems depth techniques](gems-depth-techniques.md) | 2026-11-25 | 33 chapters from the three GPU Gems books that use depth, sorted by category. Each is mapped to the PVR's parts with ledger costs and a host test. Also: what the PVR already does in hardware (sorted translucency, hidden-surface removal and table fog), and six ideas, J1 to J6. ESTIMATE / OPEN. |
| [Depth fog and glow ideas](depth-fog-ideas.md) | 2026-11-25 | Depth fog and light in film and television. What the PVR's table fog already does. Whether fog could fill the space between the bands of the Full compare chain, and what that costs against the shadow mask. All ESTIMATE or OPEN. |
| [Heat haze reference](heat-haze-reference.md) | 2026-11-25 | The owner's reference heat haze, measured frame by frame. Flat-topped hexagons 14 px wide (3 % of the screen's height) rise 2 px a second. Each one shifts the picture by 1 to 5 px (median 2) and changes its shift every 0.1 s. They sit in a band on the horizon with a sharp bottom edge and a faded top. MEASURED from one video. |

Outside sources: [skmp's repositories](outside-sources.md).
