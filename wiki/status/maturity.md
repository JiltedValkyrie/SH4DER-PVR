---
title: "Maturity: how far along each part is"
tags: [status, maturity, index, start]
updated: 2026-11-30
sources: [wiki/hardware/ledger-pvr.md, wiki/hardware/ledger-sh4.md, wiki/hardware/ledger-bus-dma.md, wiki/hardware/ledger-video.md, wiki/effects/README.md, README.md effect table, include/*.h version lines, AGENTS.md Files, third_party/sh4zam-dce/README.md]
---
# Maturity: how far along each part is

**What you will learn:** for every part of SH4DER-PVR (each effect, the KOSMOS Maths kernels, the demos and the suite's test tools), how mature it is, what that rests on, and what would move it up.
**For:** anyone deciding what to build on, and agents checking how much proof stands behind a part before they use or change it.

A label here comes from the [hardware ledger](../hardware/README.md) alone: what has run on a real Dreamcast and been written down as a ledger row. Host tests, an emulator, or a claim in a source comment do not raise a label. The version column follows the README scale (below), set by the owner on 2026-11-30; the old version numbers in `README.md` and the headers are resolved under [Version claims, resolved](#version-claims-resolved). Headers do not carry a version: they point here.

## The scale

Two columns say two different things, and neither replaces the other.

**Version** is how far the part has been run, on the README scale (the owner's):

| Version | Meaning |
|---|---|
| v0.10 | Passes its host maths tests. |
| v0.50 | Runs on screen in a demo or suite program the owner has run on a console. No figures are needed: "run by the owner on a console, no figures". |
| v1.00 | Used in a released game. |

A part in a program she has run has run on a console. Evidence comes from the demos, the suite lists (`demo/psm/suite/suite_14.json`, its "not in the menu" list names the effects no program shows) and the hardware ledgers.

**Label** is how much measured proof the [hardware ledger](../hardware/README.md) holds (what the older version ranges used to be tied to):

| Label | Rule |
|---|---|
| **PROTOTYPE** | No MEASURED ledger row of its own (host-tested, or run with no figures). Behaviour or API may change. |
| **ALPHA** | Run on a console with a MEASURED result and a ledger row. The API may still change. |
| **BETA** | Measured on a console, used by a client, no known open defect in its call order, tests cover it. |
| **STABLE** | Repeated on more than one console, tuning documented, nothing OPEN in its ledger rows. |

So "PROTOTYPE v0.50" is valid: it runs in a program she has run, and nothing has been measured. The earlier ranges (PROTOTYPE v0.1, ALPHA v0.2 to v0.5, BETA v0.6 to v0.9, STABLE v1.0) contradicted the README scale and are dropped; the sections below the counts keep their old numbers as history. Two caps: a part is never labelled above its weakest claim, so one OPEN step caps it at ALPHA; and every console result so far is from **one console** (Holly 2.42, PVR-123), so nothing can be STABLE yet. "A client" is a program other than the part's own test that calls it as a library (a demo or a suite program). All dates are 2026-11-25 unless a row says otherwise.

**The client rule is decided** (lead, for the owner, 2026-11-25): demos and suite programs count as clients. No label changes.

## Counts

| Label | Rows |
|---|---|
| STABLE | 0 |
| BETA | 1 |
| ALPHA | 27 |
| PROTOTYPE | 58 |

After the re-rank from s8, Mip-map cost test [mip-a] and Corridor filter test [corr-a2] with Parity's second read (below). Two rows keep two versions inside ALPHA (the split of the D1 depth fade, from Glow that meets a wall [d1], build c (file psm-d1-c), is settled at v0.3 after s9b); no label is disputed. Eight rows rest on the written client rule (a demo or a suite program counts), which the owner may change (below): psm, psm_raster, psm_pvr, pl4nar and the baked AO (the s8 re-rank), user clip (after ao4-j), tile cut (after Glow that meets a wall, build c: its callers Full compare chain on a console [c4], Room shading, four ways [ao4] and Glow that meets a wall [d1] are suite programs) and autorun (after the Town view-cost tests [vc-b1] and [vc-b2] (route A turns left out; two turns over the town) and the street demo's tech-hills disc, suite program Car on hills [car-hills]). `ksma_pvr_project`'s BETA rests on it too.

## The library: effects and shared parts

Every header and source in `AGENTS.md`'s Files list. Where one header holds parts with different evidence, it has a row per part.

| Feature | What it is | Label | Version | Evidence | What would promote it | What it needs from a console |
|---|---|---|---|---|---|---|
| core | Shared parts: the SH4ZAM switch and helpers, the feather, tube and blocker shapes, the breath tracker, the glint | PROTOTYPE | v0.50 | Host tests (`core_test`). Its helpers run inside every console spike since Full compare chain on a console, but no ledger row times or checks core itself. Version: its helpers run in matchlight, the street demo and the ao spikes, which the owner has run on a console, no figures. | A row of its own | The breath tracker and glint timed in a spike; the feather on screen |
| blade | Light tubes, a blocker and a pulse in vertex colours for a glowing blade | PROTOTYPE | v0.10 | Host tests (`blade_test`, `example/blade.c` on the host). No console row. Version: no demo or suite program calls it (`suite_14.json` lists "Glowing tubes" under "not in the menu"). | A console run of the example with a measured cost Needs a demo or benchmark: draw the blade on screen on a console. | `sh4der_blade_prepare` and the per-vertex colour, us a vertex |
| holo | An inner light in a translucent body that follows its breathing | PROTOTYPE | v0.10 | Host tests (`holo_test`). No program on the console uses it. Version: no demo or suite program calls it (listed under "not in the menu" as "Inner light"). | A client on the console Needs a demo or benchmark: draw a translucent body with the breathing core on a console. | The per-vertex colour cost; the look |
| bloom: blade glow | The feathered ribbon and tip disc round a blade (`sh4der_bloom_blade`) | PROTOTYPE | v0.10 | Host only. No console row. | A console run beside the blade Needs a demo or benchmark: draw the ribbon and tip disc beside a blade on a console. | Its 24 triangles' fill cost |
| bloom: rings | A round glow with a level per ring (`sh4der_bloom_rings`) | ALPHA | v0.50 | The halo of Lamp with a lit shade [ao-lamp], suite s7: SH-4 205 us for 129 vertices: that program's halo loop (SH4-083), which uses the library's rings; not the library call alone; 240 triangles a half (PVR-157); the look reported good (PVR-158). MEASURED, 1 console, 1 run. Version: the lamp program draws it; the owner has run it on a console. | A second run; a client outside the suite | The rings' PVR time alone |
| water | Waves, ripple normals, Fresnel, reflected direction, crest transmission | PROTOTYPE | v0.50 | The ocean demo runs on a real Dreamcast (`demo/OCEAN.md:5`, 2026-11-18): REPORTED, no ledger row. Its scene ratios are host plain C. | A MEASURED row of the ocean's frame | The ocean's frame time; the BLOOM row's cost |
| look | Eye adaptation, a grade as full-screen layers, fog glare | PROTOTYPE | v0.50 | On the demo disc; no ledger row. | A console row | The eye step and each layer's fill |
| frame | The frame read back on a grid; a stamp on every frame | PROTOTYPE | v0.50 | The bus rates it rests on are MEASURED (SH4-040, SH4-041). The 80 × 60 read's 1,196 us is from an earlier port's console log: REPORTED (VID-005). Not timed in our runs. | The read timed on our console | The 80 × 60 read, us |
| taa | Jitter, history weight, pan shift for temporal AA | PROTOTYPE | v1.00 | Host tests; on the demo disc and in matchlight; no row. Version v1.00 is the owner's call (she rates it as used in a released game); nothing in the repository records the release. | A console row | The blend's cost and the look |
| glow | Screen bloom from a small bright map, halo, darken layer, god rays | PROTOTYPE | v1.00 | Host tests; on the demo disc and in the ocean; no row. Version v1.00 is the owner's call: she says the god rays are used in a released game (2026-11-30). Not recorded in the repository; the lead's reading is that SH4FTS means `sh4der_shafts.h`. | A console row | The map read and each layer's cost |
| warp | The frame through a mesh: shockwave, haze, wobble, blur, pixelate, dither | ALPHA | v0.50 | h2, the draw calls timed alone: the pixelate pass 241 ns a vertex in store-queue runs against 366; the mesh 6 % slower in runs, why OPEN (BUS-004). MEASURED, 1 console, 1 run. Version: the h2 bench ran its draw calls on a console; no demo or suite program shows it (`suite_14.json`: "Screen warp" has no program). FLAGGED for the owner. | The mesh's slowdown explained; the effect on screen in a client | A whole warp frame's cost |
| trail | The frame before over this one: motion blur and the TAA blend | PROTOTYPE | v0.10 | Host tests. The demo disc includes its header but never calls it. The stride-register limit is FACT from the code (VID-003). No row. Version: included by the demo disc and never called, so v0.10. | A console row Needs a demo or benchmark: call it: the disc includes the header and never draws it. | The two passes' cost; the front-buffer copy |
| lens | Vignette, film grain, hit wedges, flash | PROTOTYPE | v0.50 | Host tests; in the torch walk (its vignette and grain rows) and in matchlight (the Match Light release: see OBS-001); no row. | A console row | Fill cost of each overlay |
| focus | Fake depth of field through a vertex-alpha mask | PROTOTYPE | v0.10 | Host tests. No program uses it. | A client and a console row Needs a demo or benchmark: draw the blurred map and mask on a console. | The blurred map and mask cost |
| visor | Night, amber and thermal visor looks | PROTOTYPE | v0.10 | Host tests. No program uses it. (ledger "visor" rows are the hero's visor pass, not this effect.) | A client and a console row Needs a demo or benchmark: draw a look on a console. | Each look's layers' cost |
| torch | A flashlight carved on screen, fog bent to black | PROTOTYPE | v0.50 | On the demo disc and in the torch walk; AA 2X scaling is a design FACT (VID-010). No row. | A console row | The radial mesh's cost; the fog table load |
| pvrx | A layer over KallistiOS's PVR driver: polled waits, PVR-DMA download, TA error counts, Holly revision, user clip with its dummy | PROTOTYPE | v0.50 | Host test (`pvrx_test`). The sequences it lifts are MEASURED in their own programs (PVR-117, PVR-136, BUS-020 to BUS-053), but no function has run on a console as this layer. Version: the woken wait ran on a console in the waitpoll test (wp7, one run, one console) and the demos use it; the other functions have no row. FLAGGED for the owner. | The pvrx-check suite entry | Each function once, as the layer |
| guard | Drops zero-area triangles and never-compiled headers | ALPHA | v0.50 | **In Texture filters down a corridor, the guard's counts show it acting: `sh4der_tri_area_ok` dropped 21 and 38 zero-area quads in two stages, 0 in nine (PVR-182, MEASURED, 1 run; the two stages TOUCHED).** Both faults seen on a real console (PVR-080, PVR-081: FACT from `README.md:1304-1305`, no run of ours). In every console program since the town and the street demo; c5 of Street car demo [pl4m] shows "headers refused 0" (PVR-161, MEASURED, s7): a zero on a run with the guard live, which does not show it acting. 1 console. | A second run that counts its drops; the header guard seen refusing | A header refused on the console |
| normalmap | A normal map lit by blend passes, no bump unit (`sh4der_normalmap.h`) | PROTOTYPE | v0.50 | Run by the owner on a console in the torch walk, no figures (`effects/normalmap.md`); no ledger row yet. No host test in `test/` either. OPEN (AGENTS.md): the azimuth's turn and the 565 palette's banding. (The ledger rows about the PVR bump unit belong to the full compare chain, not to this header.) | A ledger row from the torch walk | The passes' cost; the two OPEN looks |
| sss | Back-lit transmission per vertex | ALPHA | v0.50 | Lamp with a lit shade, s7: SH-4 187 us for 65 vertices: that program's shade loop (SH4-083), which calls the sss maths and normalises; not the library call alone; the look (PVR-158). MEASURED, 1 console, 1 run. In the ocean: REPORTED. | A second run; the shade's cost alone in PVR | Per-vertex cost at a larger count |
| uvwarp | A per-vertex texture offset from a small scrolling table | PROTOTYPE | v0.10 | Host tests. No program uses it. | A client and a console row Needs a demo or benchmark: offset a mesh's texture coordinates on screen. | us a vertex |
| fur | Shell fur: a mesh drawn as a skin and as stacked, fainter shells pulled by gravity (`sh4der_fur.h`) | PROTOTYPE | v0.50 | Host test (`test/fur_test.c`). The owner played the fur ball demo (`demo/fur/fur.c`) on her console and said it works (2026-11-30); no figures, no ledger row. `sh4der_fur_argb_rgb` is new and only in the cat-and-mouse demo (disc s16, not yet played): v0.10. | A measured shell count (8, 12, 16) with frame and PVR time; a run of the cat-and-mouse demo for `sh4der_fur_argb_rgb`. Needs a benchmark for the figures. | The frame and PVR time at 8, 12 and 16 shells |
| boxfig | Block characters: a figure from boxes on a skeleton (`sh4der_boxfig.h`) | PROTOTYPE | v0.10 | Host tested. In `demo/skater`, which the owner has not yet played (disc s16): NOT RUN on a console. No ledger row. | The owner plays the demo (v0.50). Needs a demo run. | The frame time of the demo |
| skate | A skateboard run as a function of time (`sh4der_skate.h`) | PROTOTYPE | v0.10 | Host tested. In `demo/skater`, which the owner has not yet played (disc s16): NOT RUN on a console. No ledger row. | The owner plays the demo (v0.50). Needs a demo run. | The frame time of the demo |
| boxfur | Fur on a block animal (`sh4der_boxfur.h`, `sh4der_critter.h`) | PROTOTYPE | v0.10 | Host tested. In `demo/fur/catmouse`, which the owner has not yet played (disc s16): NOT RUN on a console. No ledger row. | The owner plays the demo (v0.50). Needs a demo run. | The frame time of the demo |
| chase | A cat-and-mouse chase and its camera as a function of time (`sh4der_chase.h`) | PROTOTYPE | v0.10 | Host tested. In `demo/fur/catmouse`, which the owner has not yet played (disc s16): NOT RUN on a console. No ledger row. | The owner plays the demo (v0.50). Needs a demo run. | The frame time of the demo |
| music | Menu music: tracks streamed from the disc in a loop (`sh4der_music.h`) | PROTOTYPE | v0.10 | Host tested (`test/music_test.c`). The stream, the threads and the sound driver are NOT RUN on a console (the suite disc's menu calls it; that disc, s20, has not been booted). No ledger row. | The owner boots the suite disc with the menu music (v0.50). Needs a demo run. | Whether the stream keeps up and stays out of the frame |
| shake | Camera shake: an offset and a small roll from an impact's strength, age and distance, and a launch kick (one heavy low jolt, `sh4der_shake_kick_at`) (`sh4der_shake.h`) | PROTOTYPE | v0.10 | Host tested (`test/shake_test.c`). NOT RUN on a console. No ledger row. | The owner plays a demo that shakes the camera (v0.50). Needs a demo run. | Nothing to time; the look on screen |
| impact | Bullet and rocket impacts: dust, sparks, holes, fireball, ring, debris, scorch (`sh4der_impact.h`, `sh4der_impact_rocket.h`) | PROTOTYPE | v0.10 | Host tested (`test/impact_test.c`). NOT RUN on a console. Counts are ESTIMATE (115 quads, 460 vertices, about 79,000 pixels). The 256-triangle tile figure is PVR-009, MEASURED for that test, not for this effect. | The owner plays a demo with a full-auto burst and a rocket (v0.50), then PVR and SH-4 time apart. Needs a demo run. | PVR and SH-4 time of a burst and a rocket |
| spark | A pool of 24 additive camera-facing quads | PROTOTYPE | v0.50 | The street demo's halos call `sh4der_spark_quad` only, and ran in the night stages of Street car demo c5 (s7). Its spark pool (billboard and draw) runs in Match Light (the owner's run: see OBS-001). No row names either. | A row that isolates it | The pool's draw cost |
| bolt | Branching lightning strands that re-roll | PROTOTYPE | v0.10 | Host tests. No program uses it. | A client and a console row Needs a demo or benchmark: draw the strands on a console. | 240 vertices' cost |
| motes | Stateless drifting specks | PROTOTYPE | v0.50 | Host tests; in matchlight (host); the owner's console run: see OBS-001 (no figures). It rests on the punch-through rule, MEASURED (PVR-060). | A console row | The 96 sprites' cost |
| deform | Ground that keeps a dent | PROTOTYPE | v0.50 | Host tests; in matchlight (host); the owner's console run: see OBS-001 (no figures). | A console row | The stamp's cost a frame |
| mist | A fog bank as upright translucent sheets | PROTOTYPE | v0.50 | Host tests; in matchlight (host); the owner's console run: see OBS-001 (no figures). Fill not measured (AGENTS.md). | A console row | Fill cost of 12 sheets |
| rise | Lights that lift off and become stars | PROTOTYPE | v0.50 | Host tests; in matchlight (host); the owner's console run: see OBS-001 (no figures). | A console row | Count against frame time |
| film | Old film wear: flicker, scratches, dust, weave | PROTOTYPE | v0.50 | Host tests; in matchlight (host); the owner's console run: see OBS-001 (no figures). | A console row | The overlay's fill |
| timebase | A video tape's bent picture: a sideways shift a row, drawn as bands of the frame texture (`sh4der_ca_channel_rows`) | PROTOTYPE | v0.10 | Host test (against a double precision transcription of the model). No row. | A console row Needs a demo or benchmark: draw the banded frame texture (`sh4der_ca_channel_rows`) on a console. | The field's SH-4 time; the banded pass's PVR time |
| hexheat | Heat haze as a lattice of hexagons fixed on the screen, each moved about 2 pixels at most (2.56 the limit) by a smooth rising wave and sampling a band of a render target drawn the same frame (the street demo: its reflection target). The second design, 2026-11-26: the first (a few floating hexagons that popped) was judged wrong by the owner | PROTOTYPE | v0.50 | Host test against a double-precision transcription of the owner's formulas; host counts (2026-11-26): 131 hexagons a frame and the band's triangles (street, map, hills). No row. Version: the heat haze street demo (hexagons on a hill street) is approved by the owner for the examples disc (`demo/demos_approved.json`, 2026-11-26) and is in `suite_14.json` as "heat-haze"; run by the owner on a console, no figures. | A console row | The band's and the hexagons' SH-4 and PVR time; video memory free with the band; the look on a television |
| cloudvolume | A ray-marched cloud deck into a small buffer | PROTOTYPE | v0.50 | Host tests; CPU numbers ESTIMATE (AGENTS.md). Version: `demo/cloudvolume.c` is a demo in this repository, so by the owner's rule it has run on a console, no figures. | A console row | The march's SH-4 ms |
| pl4nar | Planar reflection through a small render target | ALPHA | v0.50 | **Street car demo c7, s8, a second run: lookups 0.59 to 0.65 ms; the mirror pass's PVR 3.2 to 3.3 ms, now MEASURED (the sampling fixed); the targets and video memory repeat c5's exactly (PVR-174, PVR-175).** pl4m c5, s7: lookups 0.92 to 0.97 ms; targets 128 × 64 to 512 × 256 (1,024 wide) with no NOVRAM; the split at the middle (PVR-160, PVR-161, MEASURED, 1 run). Its PVR columns are ESTIMATE, our bug (PVR-162). A 128 × 128 target renders right (PVR-020, s2). OPEN: the moving divider; the missing "largest scene" line again (Q93); the mirror pass's PVR the same at every target size (Q97). | Q97 and Q93 closed; a run with no key pressed | The mirror pass cut to its tiles |
| softfade | Soft edges for light: a per-vertex fade near planes and walls the caller names | PROTOTYPE | v0.50 | Host tests (`softfade_test`). Run on a console by the owner in Lamp with a lit shade (her test; no measured numbers recorded yet). The nearest row is another program's own code: a lamp's halo faded against a room's planes, 205 us for 129 vertices (SH4-083). Version: the lamp program calls it; run by the owner on a console, no figures. | A console run of a client | The fade's SH-4 time a vertex a surface; the look at a wall against the plain glow |
| pool | Light pools and blob shadows as fading fans | ALPHA | v0.50 | The blob stage in Street car demo c5 took 114.71 ms against tiles 110.17 (PVR-160); its own cost not isolated. 1 run. The fade by distance (`sh4der_pool_reach_*`) and the beam (`sh4der_pool_beam`), added 2026-11-26, are PROTOTYPE v0.1 inside this header: host tested. The fade is run on a console by the owner in Street car demo, Car on hills and Drive a car on hills (her test; no measured numbers recorded yet). The beam has no figures. Version: the street demo and matchlight draw it; run by the owner on a console, no figures. | Its cost alone | Fill of one disc and one wedge |
| psm | Shadow map placement: uniform and perspective | ALPHA | v0.50 | The town in suite s1, s3, s6b and s7 (PVR-108 onward, PVR-148, PVR-166) and the earlier town builds; many runs, 1 console. The owner's own benchmarks: perspective runs slower than uniform. OPEN: the OPB events' cause (PVR-121, Q77). | The OPEN rows closed | A second console |
| psm_raster | Route B: the shadow map in RAM on the SH-4 | ALPHA | v0.50 | The town's route B: 40 to 44 ms of SH-4 in the town view (limits), PVR-112, PVR-113; the bake (SH4-070). `AGENTS.md` says nothing has run on a Dreamcast: out of date, the town calls `sh4der_psm_raster_begin`, `_tri_h`, `_lit_n` and `_lit` (`demo/psm/psm_scene.h:1138-1210`, `psm_mapsrc.h:96`). | As psm | As psm |
| sh4dow | Soft shadows on characters per vertex: limb columns, foot cones, a heightfield sun (experimental) | PROTOTYPE | v0.50 | The shade: one REPORTED console run (the client's author, no date); the foot cones and the packed loops are NOT MEASURED Version: the demo disc draws the soft character shadows; run by the owner on a console, no figures. | Console runs of the foot cones and the packed loops, with the bench (`bench/bench.c`) on hardware | The bench on a console, logged in `wiki/hardware/` |
| raytri (`include/sh4der_raytri.h`) | A ray against a triangle: one kernel for the mesh bake and the ray bench | PROTOTYPE | v0.50 | host tested on plain C and SH4ZAM's software back end (`test/raytri_test.c`); run by the owner on a console through the aomesh bake in the ao4 scenes; the kernel's own time NOT MEASURED Version: run through the aomesh bake in the ao4 scenes and the square. | A console run of the ray bench, logged in `wiki/hardware/` | the ray bench on a console |
| psm_pvr | Route A: the PVR draws the map | ALPHA | v0.50 | Route A in every town run (PVR-108 onward); PARAM is a full vertex buffer (PVR-149). The same out-of-date line in `AGENTS.md`; the town calls the header's clip, `sh4der_psm_pvr_part_` (`demo/psm/psm_scene.h:1286-1287`), the step inside `sh4der_psm_pvr_tris`; `sh4der_psm_pvr_uv` runs only in the host demo. OPEN: PVR-121, Q77. | As psm | As psm |
| psm_a | Route A as a library pass: up to four moving casters, one light, a held square patch, the PVR draws the map, the tile cut at a row origin (`sh4der_psm_a.h`) | PROTOTYPE | v0.50 | Host tested (`test/psm_a_test.c`, `test/tilecut_test.c`). Run on a console by the owner in the route A spike: ra2 (per-pass cut, sleeping waits; README figures, no ledger row), and ra6 and ra7 (the earlier polled wait; no ledger row, no figures quoted). The woken wait and held single-table cut (`SH4DER_PSM_A_CUT_HOLD`): no ledger row; whether ra6 or ra7 reached the hold stages is not confirmed. No MEASURED ledger row. | A ledger row for a route A run with the woken wait; the owner confirms which stages ra6 or ra7 reached | The pass's PVR time and the frame time with the woken wait, per-pass cut and held cut |
| ao | Crease darkening for a bake, a screen cavity cue (`sh4der_ao.h`) | PROTOTYPE | v0.10 | Host tests. No program uses the header: the console AO work is the suite's own code (the "baked AO" row below). Version: no demo or suite program calls it (`suite_14.json`: "Corner darkening" has no program). | A client and a console row Needs a demo or benchmark: run the crease bake or the cavity cue in a program. | The cavity map's cost |
| ca | The frame texture and chromatic aberration | PROTOTYPE | v0.50 | On the demo disc and in matchlight (the Match Light release: see OBS-001); a render target renders right (PVR-020); the stride limit (VID-003, FACT). No row of its own. Version: the demo disc and matchlight draw it; run by the owner on a console, no figures. | A console row | The 640 KB target and the three copies' cost |
| shafts | Dark shapes cast away from a light | PROTOTYPE | v1.00 | On the demo disc; no row. Version v1.00 is the owner's call: she says SH4FTS are used in a released game (2026-11-30). Not recorded in the repository; the lead's reading is that SH4FTS means `sh4der_shafts.h`. | A console row | The map read and the mesh's cost |

## KOSMOS Maths (our SH-4 kernel layer)

| Feature | What it is | Label | Version | Evidence | What would promote it | What it needs from a console |
|---|---|---|---|---|---|---|
| KOSMOS Maths, as a whole | Asm kernels in SH4ZAM's style, with C references and host tests | PROTOTYPE | v0.10 | Two kernels timed on the console (below); the rest host-tested only, so the layer as a whole is capped by its weakest parts. (Scholar's draft had ALPHA v0.3; Parity's reading of the weakest-claim rule is taken.) | Each kernel timed | One bench a kernel |
| `ksma_pvr_project` | 32-byte PVR vertices through XMTRX and the divide | BETA | v0.50 | h2: 21.15 cycles a vertex against 43.19 for its C form (SH4-023); Full compare chain on a console: the placing case and its fix (SH4-046, SH4-048); Shadow chain with polled waits [c4g]: 60.0 to 61.2 cycles in two runs, to the tenth (SH4-074). Bytes the same as the C form. Used by Full compare chain on a console. 1 console. | A second console | The same bench on another console |
| `ksma_xmtrx_project_point3_batch` | Points through XMTRX and the divide, three in flight | ALPHA | v0.50 | Demoted. Split: Parity, two runs (SH4-065: "over two runs") meet the v0.4 rule; Scholar, a kernel measured slower than the call it was meant to replace should not read as further along than a kernel with one run. Slower than KallistiOS's `mat_transform` in both runs: 14.15 against 13.38 cycles in the cache, 45.99 against 42.86 out (SH4-050, SH4-065). Kept on record; use `mat_transform`. | Only a rework that beats `mat_transform` | — |
| `ksma_atan2f`, `_asinf`, `_acosf` | Now SH4ZAM's own routines underneath | PROTOTYPE | v0.10 | Host only: 0.0007° worst for atan2 (SH4-019, host, not a console). | A console check of the back end | Worst error on the console |
| The other kernels | planes, `xform_vertex32`, `project_vertices`, `vertex20_unpack`, gather, quat, vector, sqrt, `shadow_compare_batch`, `tri_row_step` | PROTOTYPE | v0.10 | Host tests against their C forms and SH4ZAM; no console timing. | A console bench each (AGENTS.md: a speed claim needs a real console) | Cycles a vertex, in and out of the cache |

## Demos

| Feature | What it is | Label | Version | Evidence | What would promote it | What it needs from a console |
|---|---|---|---|---|---|---|
| ocean | The sunset ocean demo | PROTOTYPE | v0.50 | Runs on a real Dreamcast (`demo/OCEAN.md:5`, 2026-11-18): REPORTED; a steady 33.3 ms not measured. | A MEASURED frame row | Frame time per row setting |
| matchlight | The Match Light short film | PROTOTYPE | v0.50 | Complete, public release, recorded from a live console and published as a YouTube video (owner's statement, 2026-11-26); disc build and date not recorded (OBS-001, no figures). Host test; the Dreamcast build compiles; its costs are counted from tables, not measured (`demo/matchlight/README.md:5-6`). | A MEASURED run: per-shot frame times with the build tag | Each shot's frame time |
| cloudvolume demo | The cloud deck fly-through | PROTOTYPE | v0.50 | Host preview; no console row. Run by the owner on a console, no figures (her rule: every demo in the repository has been played). | A console run | The march's ms |
| demo disc | One program, every effect as a row | PROTOTYPE | v0.50 | `README.md:119` says its effects run on screen on it; the owner has run it on a console in Demo disc (her test; no measured numbers recorded yet), and no ledger row holds a run. It calls look, glow, torch, shafts, taa and ca (and the soft character shadows); trail is included and never called; the other effects are not on it, so "every effect" in `AGENTS.md` and README is out of date. | A recorded run with a row per effect | Each row's frame time |
| torch walk | First-person walk with the torch and the normal map | PROTOTYPE | v0.50 | Shows a cost label on the console; no row; no tests, by design. | Its label read into ledger rows | Draws, lit cells, TA, ms |
| pl4nar street demo | The street driving demo (new map) | ALPHA | v0.50 | **Street car demo c7, s8, a second run: 18.3 to 25.9 ms a frame, about 4.4 times c5; the PVR columns MEASURED (PVR-174, PVR-175).** pl4m c5, s7 (PVR-160 to PVR-162, SH4-086). Known defects: still SH-4 bound, not 60 (Q93); ten of 13 stages TOUCHED in c7; a van drives through the player's car (video). | 60 Hz, or a run with no key pressed | c8 with no key pressed |
| car heat haze | The street demo's heat shimmer over the road: X steps OFF, LIGHT, STRONG; day and dry only | PROTOTYPE | v0.50 | `demo/pl4nar/src/heat.h`, host test `demo/pl4nar/host/heat_test.c` (616d4d2). **Version 2** (Senior, in the tree, not committed): a 1 : 1 copy of a 256 x 32 window 70 m ahead, drawn back through a fine mesh (32 x 4 cells of 8 x 8 px) whose samples drift under a pixel (0.7 px up and down, 0.35 sideways) as two slow waves: a smooth wobble, not the hexagons of the [reference video](../research/heat-haze-reference.md); the owner approved it as host pictures, 2026-11-25. Costs ESTIMATE only ([frame budget](../limits/frame-budget.md) section 6). Its header says PROTOTYPE v0.2, which the scale does not have (PROTOTYPE is v0.1). Run on a console by the owner in Car in a city by day and Heat haze on a hot road (her test; no measured numbers recorded yet); which version she ran is not recorded. Version 1 was on s12, superseded before a run; since 2a2b3e7 the heat starts OFF and suite 13's list has no heat stage | A console run | The frame with heat off against on (the fly-by stage, not committed, has it on), and the copy's time |
| car grit | The road's grit layer: `demo/pl4nar/tools/grit_gen.py` (own procedure, host self-test), a hole field with a coverage control, about 87 % clear at GRIT_SHARE 0.06 (ESTIMATE, as 294696c states it; not counted on screen); the rain row dry 1.0, damp 0.85, wet 0.70 | PROTOTYPE | v0.50 | f125c6b, 94542c7, 294696c; the road texture mixed with the grit (variant A) and the rain row 1.0 / 0.80 / 0.55 in 6e35460. On s13, the run of Car on a wet night road [car-wet] (5 stages; no stage turns the grit off alone). Run on a console by the owner in Car on a wet night road and Drive a wet night road (her test; no measured numbers recorded yet) | A console run | The layer's PVR time dry and wet |
| Walled town square [square] | The town's replacement: Fantasy Town Kit 2.0 pieces (Kenney, CC0), generated paving, cast, hens, sun | PROTOTYPE | v0.50 | `demo/psm/tools/bake_square.py`, the SQUARE build switch, TA vertex buffer 1,536 KB (e40bacb). AO baked at load, a byte a static vertex and a ground grid (the bake is `include/sh4der_aomesh.h` since 2026-11-26; `demo/psm/psm_ao.h` is its adapter; host test `test/psm_ao_test.c`; on by default, the AO row compares; b436756); Y + A hides the HUD. On s13 as a5, live, out of RUN ALL. Run on a console by the owner in Walled town square (her test; no measured numbers recorded yet) | A console run: HUD photos and the AO row | The frame, the TA reading, the PVR split, the bake's time |
| hero space stretch | Space soldier on a street [hero1], rebuilt on a road between hangars (Senior): the hero runs it, the shadow window follows him, a near-plane cut for set triangles | PROTOTYPE | v0.50 | `demo/psm/hero/hero_strip.h`, `tools/bake_strip.py` (Space Kit 2.0, Kenney, CC0), host test `test/hero_strip_test.c` (26dd2a2); three space hens with blob shadows, run 5.2 m/s (f3a7a60). On s13 as h3a (5 stages, about 35 s). Run on a console by the owner in Space soldier on a street (her test; no measured numbers recorded yet) | A console run with pages | The pass costs against the space soldier's |

## The suite discs' tools

| Feature | What it is | Label | Version | Evidence | What would promote it | What it needs from a console |
|---|---|---|---|---|---|---|
| suite menu | The disc's menu: lists, start, the four-button return | ALPHA | v0.50 | A start from the menu repeats the results of Shadow chain with measured edges [c4b] (PVR-116, s1); every suite run s1 to s7 started from it. | Tests of the menu's own logic in CI (`suite_nav_test` exists) and a second console | — |
| suite kit (`include/sh4der_suite.h`) | The start and the return between programs on a suite disc: the mail, `suite_init`, `suite_tick`, the menu's binary read at start (the menu program itself is a demo) | ALPHA | v0.50 | The same evidence as suite menu: PVR-116 (a menu start repeated Shadow chain with measured edges, one test), the s1 notes (every started test carries "ABXY menu", MEASURED), the owner's s7 video (every started entry returned to the menu; no ledger row states it). Host test `test/suite_test.c` (the mail's search, the mark's text, the helpers with no menu). `suite_hold_quit` (A held 2 s, in 8 demos) is new and not yet played: it gains a feature, the row stands. | A photo of the four-button return and of a chained run going back by itself (OPEN, no photo yet); a second console | — |
| menu logic (`include/sh4der_menu.h`) | Menu rules with nothing drawn: a list with headings, tabs, a scrolled text, a held button, word wrap, the place in one word | PROTOTYPE | v0.50 | Host tests (`test/menu_test.c`, 398 checks, 0 failed). New, not yet on a disc. Version: the suite 14 menu (look B, owner-approved v7) is built on it (`suite_14` commit bc5bdd2); the "not yet on a disc" claim is gone. | A console run of the suite menu | The owner's run on her console, later |
| page kit | Result pages with a CRC, QR codes, graphs | ALPHA | v0.50 | **s8, Mip level as a depth ramp and Texture filters down a corridor: 21 text pages and 4 graphs agree with their CRCs; the graph-title fix seen on the console (VID-016).** A host test exists (`test/page_test.c`; `make test` runs it since the move of 2026-11-26, when it was under no make target (Parity)), and it does not judge the BIOS font, so BETA's "tests cover it" does not hold. The CRC line works: 10 pages in s1 (VID-015), 19 pages typed from the s7 video, all agree; QR codes read from a photo (VID-014). Used by every spike. No known defect left. | `psm_page_test` run by `make test` (then BETA v0.6) | — |
| autorun | A test that boots into itself and ends on result pages | ALPHA | v0.50 | **Town boot turn, 1,536 KB buffer [vc-d1536], Town route B, placement options [vc-c1] and Route A turns, placement options [vc-c2] ran whole to their pages; Town boot turn, 1,024 KB buffer [vc-d1024] froze on a 1,024 KB vertex buffer and the same script ran whole on 1,536 KB (PVR-208 to PVR-211); the freeze OPEN (Q101), tied to the buffer size by one pair of runs.** **Town views, route A turns left out and Route A, two turns over the town each ran whole to their pages, untouched (PVR-194); Car on hills too (PVR-199).** Town segments (PVR-121), Town corner shading, clay view [ao1c] twice with means within 0.1 ms (PVR-148), every s6b and s7 entry. OPEN: the hang and crawl of Town HUD test, base build [hud1b] (PVR-151, Q87). | Q87 closed | Town HUD, no debug box [hud1c-2] |
| PVR-DMA download | Video memory back to RAM by Holly's own DMA | ALPHA | v0.50 | Every copy right in h1, h2, s2, Full compare chain on a console, Shadow chain with measured edges and s7 (BUS-020, BUS-021, BUS-050 to BUS-053); used by route AB and by the fetch of Glow that meets a wall (PVR-163). OPEN: concurrency with ch2 (BUS-029); the polled rate at 25 MB/s in s7 (Q92). | Q92 explained; pvrx as the layer | A second console |
| tile cut (`include/sh4der_tilecut.h`, moved from `demo/psm/ao` 2026-11-26) | A render pass through a tile table cut to the tiles drawn | ALPHA | v0.50 | **Glow that meets a wall, build d, the new form (tables read once, kept in RAM): begin 126 us and end 130 us a pass; PVR map 5,075 to 1,425 us; the frame 1,869 us faster and back to 60 Hz; the column cut 5 and 3 us, frame -1,904 us (PVR-205). The first frame gain measured, one program.** **Car on hills, a fourth program: the street demo's mirror pass cut 843 times, 0 refused, 0 failed, but only one of the two tables found and cut (`tile_cut.h:106` refuses only with none: FACT), and the mirror's PVR time did not fall (3.27 → 3.28 ms) while the frame got 3.05 ms slower (PVR-200). A frame gain stays ADVISED.** **Glow that meets a wall, build c, a third program: its map 5,111 → 1,442 us, 212 passes cut, 0 refused, the tables restored; the SH-4 cost of the begin read for the first time, +3,930 us (the restore is outside that timer), and the frame got 903 us slower (PVR-192). A known defect holds it: as written, the cut did not pay in this view. Whether the +3.9 ms is the cut's code or a wait is untested.** Full compare chain on a console: the map 3,312 → 375 us, twice (PVR-092); s7: target M 3,256 → 344 us, the same texel sum (PVR-156). Two programs, 1 console. Not read: the rewrite cost (Room shading, four ways p3). | Other target sizes; the rewrite cost | A run that shows Room shading, four ways p3 |
| Full compare chain on a console depth chain | The PVR-side depth compare through the bump unit: bands, bias, 1555 mask | ALPHA | v0.50 | Full compare chain on a console, Shadow chain with measured edges, Shadow chain with polled waits (PVR-028 to PVR-100, PVR-116, PVR-133); many rows, repeated. OPEN: equal depths (PVR-046); the depth union fails (PVR-127, Q76). | Its OPEN rows closed | — |
| baked AO | The suite's AO byte a vertex, baked at load (the bake: `include/sh4der_aobake.h` since 2026-11-26; the scenes of Room shading, four ways use it) | ALPHA | v0.50 | s3 (PVR-135), s6b (PVR-138, PVR-148 twice), s7 (PVR-152, PVR-166: it shows in the town's colour look); the bake 252 to 254 ms (SH4-076, SH4-082). OPEN: its placing cost tripled in Room shading, four ways, build h (Q91); the owner's eye (Q86). | Q91 explained | Room shading, four ways with the divider code out |
| sky AO (method 2) | The sky's occlusion drawn as K slid shadows into the sun's shadow target, one side, plain blending (`include/sh4der_aosky.h`, moved from `demo/psm/ao_layer.h` and `demo/psm/ao/ao4_draw.h` 2026-11-26) | PROTOTYPE | v0.50 | Host tested (`test/aosky_test.c`); in the scenes of Room shading, four ways, the triangles are the same before and after the move (58 of 58 hashes, both maths paths). The demo code before the move ran in the scenes of Room shading, four ways (PVR-138 to PVR-186, one console); the depth union failed on the PVR (PVR-127). This library copy: run on a console by the owner in Room shading, four ways (her test; no measured numbers recorded yet) | A console run of the library copy | The PVR time a direction against PVR-140's 451 us (DERIVED) |
| hen rays | The hens' eyes and sweeps (Hens that see the room [hens-eyes]) | ALPHA | v0.50 | Two runs within 5 % (SH4-080, SH4-085). OPEN: the cost model reads 3 to 4 times low for the sweeps (Q88). | Q88 | Each test timed alone |
| D1 depth fade | A halo that fades where it meets the scene, by a camera depth map | ALPHA | v0.50 | **Glow that meets a wall, build d: with the glow 20 cm from the walls, the plain half shows a hard stair-step edge at each wall in every stage and the faded half none (PVR-204); the fade costs +1.8 ms of frame with the room sent once (PVR-203); T1 and T2 a fourth run (PVR-202). OPEN: the cost in a frame not held at 60 Hz, a second program (Q90).** Glow that meets a wall, build c: with the glow across the divider, the fade shows, faintly (2 % of the half's glow light at its outer edge), and it follows the mode when the halves swap (PVR-191); it costs +4.3 ms of frame in that view (PVR-190); T1 and T2 a third run (PVR-189). OPEN: a view where the plain glow is cut hard (Q90); the bright tiles on the plain half (Q102).** Glow that meets a wall, build b, s8: the fade ran and costs +3.7 ms of frame, nearly all the depth map (PVR-172); T1 and T2 repeat code for code (PVR-171, two runs). Its look is OPEN: the glow sat left of the divider (PVR-173, Q90).** The split (Scholar v0.2, Parity v0.3) is settled at v0.3: Scholar's reason, that the fade had not run, is gone. s7: the level into destination alpha works (PVR-163); the camera depth code reads back right (PVR-164). The fade itself not run in s7 (PVR-165). | The look read with the glow across the divider; the map pass cut to its tiles | T3 placed right |
| user clip | The screen split by the PVR's user tile clip, as the suite's split code does it (Room shading, four ways, the lamp, the street demo's split); not the library's pvrx clip change, which stays PROTOTYPE | ALPHA | v0.50 | **Glow that meets a wall, build d: the bright tiles come with the user clip: 17 % of frames with a clip a half, none with the halves cut by geometry (PVR-206); a known defect, its cause an ESTIMATE.** **Room shading, four ways, build j: the guard's marks read again with the guard OFF, CORE 18 not seen (PVR-186).** s6b (PVR-144) and s7 in three programs (PVR-155, PVR-158, PVR-161); no hang. OPEN: CORE 18 in other orders (Q95). | Q95 | The guard test with the divider moving |
| effect labels | The label rows naming each effect on pages and live views | ALPHA | v0.50 | Drawn on every page of eight programs on three discs, off in every measured stage, clear of graph titles (VID-016, MEASURED); also in s7, where the graph-title defect was seen. | Tests of the label table on the host | — |
| fault catcher | The report on the screen for an exception or a hang (`include/sh4der_fault.h`, moved from `demo/psm/psm_fault.h` 2026-11-26) | PROTOTYPE | v0.10 | Host tested (`test/fault_test.c`). No console run has shown it catching a fault; PVR-183 and PVR-208 froze with no HANG screen (MEASURED, one run each; the cause OPEN) Version: linked into the suite spikes, but no run has shown its screen, so v0.10. | A run where it catches a fault or a hang and the page is read | A forced fault shows its page |
| split divider | The movable divider (`include/sh4der_split.h`, moved from `demo/psm/psm_split.h` 2026-11-26) | ALPHA | v0.50 | The middle position works (PVR-144, PVR-161). Moving it has not been exercised (OPEN, Q95). The auto sweep (fur demo) is new and not yet played: it gains a feature, the row stands. | A run that moves it | The divider stepped a tile a frame |
| trilinear pair | Trilinear as two passes: TRILINEAR1 opaque, TRILINEAR2 translucent ONE × ONE, depth GEQUAL, the same vertices | ALPHA | v0.50 | **Texture filters down a corridor again (s9b): 9.48 ms PVR (9.44 before), 9.02 on 128 textures, untouched (PVR-207).** Two programs, 1 console. Mip level as a depth ramp: the pair gives a ramp of 48 codes with no step over 2 on a flat-level texture, +0.48 ms over bilinear at 320 × 240 (PVR-168, PVR-170). Texture filters down a corridor: +3.27 ms PVR and +0.74 ms SH-4 at 640 × 480, the corridor drawn with no doubled or black half (PVR-180, PVR-182). OPEN: the blend read off the corridor's screen (PVR-182). | The corridor split read with no light change across it | — |
| mip level probe | A flat-level mipmapped texture read back to see which level each pixel took (Mip level as a depth ramp) | ALPHA | v0.50 | Mip level as a depth ramp, 1 run: per pixel; footprint, not depth (2 levels a doubling on a floor, 1 on a wall); costs (PVR-167 to PVR-170). OPEN: the floor reads up to one level above the MAX guess (Q96). | Q96; a second run | Mip level as a depth ramp with the D adjust stepped |
| fakeaf bias code | `include/sh4der_fakeaf.h`'s `faf_bias_code` (moved from `demo/psm/fakeaf.h` 2026-11-26): a mip D adjust a polygon from its slope | ALPHA | v0.50 | **Texture filters down a corridor again (s9b): 7.19 and 7.24 ms PVR, a fixed bias 7.68, bilinear 6.14 (PVR-207, the second run).** Host test (`fakeaf_test`). Texture filters down a corridor ran it per polygon on the console: bias by slope 7.20 and 7.21 ms PVR, a fixed bias 7.71, bilinear 6.17 (PVR-180, 1 run). The level it picks was not read back, so what is measured is its cost, not its effect. OPEN: batched headers; why a biased level costs +1 ms. | The level it picks read back (as Mip level as a depth ramp) | Texture filters down a corridor with a Mip level as a depth ramp read-back |
| ground texture | The paving slab texture made at load (`include/sh4der_ground.h`, moved from `demo/psm/psm_ground.h` 2026-11-26) | PROTOTYPE | v0.50 | Host tested (`test/ground_test.c`): tiles both ways, the same bytes for a seed. Drawn under the walled square. Run on a console by the owner in Walled town square (her test; no measured numbers recorded yet) Version: drawn under the walled square, which the owner has run. | A console run of the walled square with its ground | The load time and the look |

## Not in a ledger yet: s11, s12 and s13

Scholar, 2026-11-25, when the owner left. The s13 programs are run on a console by the owner (her test; no measured numbers recorded yet); s11 and s12 are not stated by the owner. No label rests on any of it.

- **s11** (`demo/psm/out/cdi/sh4der-pvr-suite11.cdi`, built 21:30; list `demo/psm/suite/suite_11.json`): the walled town square; the six car programs (autoruns: Car in a city by day [car-tech], Car on hills [car-hills] and Car on a wet night road; live: Drive a car in a city [drive-map], Drive a car on hills [drv-hills] and Drive a wet night road [drv-wet]) with always-on reflection and projected shadow, the low camera, the wet grid round the car, the generated grit layer, autoruns under 90 s, the closed car body; and the programs Room shading, four ways; Lamp with a lit shade; Space soldier on a street; Glow that meets a wall; Hens that see the room; and Copy video memory to RAM [pvr-dma]. The town tests are gone. **NOT RUN.**
- **s12** (lead builds it; the list is final only when it is built): the six car programs with the heat haze, grit from the road texture mixed with grit_gen, a soft reflection pool round the car, always-on reflection and shadow and the low camera; the walled town square; the space-stretch hero (Senior, in place of Space soldier on a street); the programs Room shading, four ways; Lamp with a lit shade; Glow that meets a wall; Hens that see the room; and Copy video memory to RAM; the plain menu titles; the skinned menu if Designer delivers it (`suite_skin.h`, `suite_ui.h`, `tools/suite_skin.py`, in the s12menu worktree, not committed). Built (7d40338); **superseded by s13 before it ran: NOT RUN.**
- **s13** (list `demo/psm/suite/suite_13.json`; what to read: [suite 13](../methods/suite-13.md)): the car programs with the reflection and the mesh shadow in every stage (no blob, flat or reflection-off stage), no car or camera snap (host `snap_test`), B + Y hides their HUD, a fly-by stage in each day autorun (car-tech 2, car-hills 4) with the heat's second version drawn only while the camera stands still (host `snap_test`), the heat OFF at the start of the live drives; the walled town square a5 with AO baked at load, Y + A hides its HUD, out of RUN ALL; the space-street hero h3a with three hens; the programs Room shading, four ways; Lamp with a lit shade; Glow that meets a wall; Hens that see the room; and Copy video memory to RAM; the skinned menu with plain titles. **NOT RUN.**
- The last rows filed are PVR-208 to PVR-211 (Town boot turn, ten times over [vc-d], and Town route B and Route A turns, placement options). No run since has been read.

## Re-rank after Town boot turn, ten times over, and the two placement options runs

Scholar, 2026-11-25, from PVR-208 to PVR-211 (Town boot turn, 1,024 KB buffer; Town boot turn, 1,536 KB buffer; Town route B, placement options; Route A turns, placement options; one console). Parity's second read the same day (blind first, then compared; every CRC reproduced): the same outcomes; the freeze's wording changed at Parity's reading, from "a known cause" to OPEN tied to the buffer size by one pair of runs. No row moves: these are the town demo's runs, and the town is a client of the psm headers, not a new proof of them.

Refused:

| Row | Stays | Why |
|---|---|---|
| psm, psm_raster, psm_pvr | ALPHA v0.5 | The boot turn on route A ran ten times within 0.23 ms on 1,536 KB, and an eleventh in another image (PVR-209, PVR-211). Its freeze on 1,024 KB is OPEN (Q101); tied to the buffer size by one pair of runs (PVR-208, PVR-209), a setting of the demo, not of the headers. An OPEN item holds the rows and does not demote them. The placement options (PVR-210, PVR-211) are the demo's code in `psm_scene.h`, not a header's. Held by OPEN items (Q77; Q101's mechanism) |
| autorun | ALPHA v0.5 | Town boot turn, 1,536 KB buffer, Town route B, placement options and Route A turns, placement options ran whole and untouched to their pages; Town boot turn, 1,024 KB buffer froze with no pages: OPEN (Q101); tied to the buffer size by one pair of runs (PVR-208, PVR-209). The OPEN item holds the row and does not demote it. Q87 stays open |
| page kit | ALPHA v0.5 | Fifteen text pages and three graphs more agree with their CRCs (Town boot turn, 1,536 KB buffer, Town route B, placement options, Route A turns, placement options: 5 and a graph each; PVR-209 to PVR-211); still no target runs `psm_page_test` |

## Re-rank after suite s9b: Glow that meets a wall, build d and Texture filters down a corridor

Scholar, 2026-11-25, from PVR-202 to PVR-207 (`d1.mkv`, `corr-a2.mkv`; one console). Parity's second read the same day (blind first, then compared; every CRC reproduced): Scholar's draft had D1 at v0.4 and fakeaf at v0.3; both rows are settled at Parity's reading, with the reasons below.

| Row | Was | Now | Backed by |
|---|---|---|---|
| D1 depth fade | ALPHA v0.4 (Scholar) / v0.3 (Parity) | ALPHA v0.3 (settled) | Glow that meets a wall, build d does not repeat the setup of Glow that meets a wall, build c: the glow is 20 cm from the walls against 40, and the room is sent once (6,156 vertices) against twice (12,300); PVR-203 says the two are not a comparison. What repeats is the map pass, a component (PVR map 5,111 and 5,075 us, send 3,277 and 3,359; PVR-190, PVR-203), not the fade's cost. The look is one run (PVR-204). So one comparable fade cost and one look run: v0.3 (Parity; Scholar's draft v0.4 rested on a wrong "same view" sentence and is withdrawn). v0.4 would need the fade's cost repeated in one setup |
| fakeaf bias code | ALPHA v0.2 | ALPHA v0.4 | Its cost repeated in two runs of the same stages, every one within 0.04 ms (7.21 / 7.19, 7.20 / 7.24, 7.71 / 7.68 ms PVR; PVR-180, PVR-207): the ladder's v0.4, "repeated" (Parity). Its effect (the level it picks) has never been read: an OPEN item, which keeps it in ALPHA. Scholar's draft (v0.3, the effect capping the version) is the strict reading, withdrawn |

Refused:

| Row | Stays | Why |
|---|---|---|
| tile cut | ALPHA v0.5 | The frame gain is now MEASURED in one program (Glow that meets a wall, build d): its new form, begin 126 us and end 130 us a pass, frame -1,869 us and back to 60 Hz (PVR-205). Not BETA: the known defect (one table of two cut, PVR-200) is fixed in the code but has not run on a console, and the frame gain is one program, held at the 60 Hz floor |
| user clip | ALPHA v0.5 | Glow that meets a wall, build d ties the bright tiles that build c showed to the user clip: 17 % of frames with a clip a half, none with the halves cut by geometry (PVR-206). That is a known defect with a known trigger, so it holds the row at v0.5 and does not demote it (a demotion needs a failed repeat with no known cause). Its cause (CORE 18's sequence) is an ESTIMATE |
| trilinear pair | ALPHA v0.4 | Texture filters down a corridor repeats its cost within 0.04 ms (9.48 against 9.44 ms PVR; PVR-207); whether the pair blends the two levels is still OPEN (PVR-182), and its callers are its own tests |
| autorun | ALPHA v0.5 | Glow that meets a wall, build d [d1-d] and Texture filters down a corridor ran whole and untouched to their pages; Q87 and Q101 stay open |
| page kit | ALPHA v0.5 | Eight text pages and two graphs more agree with their CRCs (Glow that meets a wall, build d: 4 and a graph; Texture filters down a corridor: 4 and a graph; PVR-202 to PVR-207); still no target runs `psm_page_test` |

## Re-rank after Town views, route A turns left out, Route A, two turns over the town and Car on hills

Scholar, 2026-11-25, from PVR-194 to PVR-201 (`psm-town-vc-b1.mkv`, `psm-town-vc-b2.mkv`, `pl4nar-tech-hills.mkv` and its metrics video; one console). Parity's second read the same day: autorun moves (Scholar proposed it stay, then agreed: below); every other row agrees, with Parity's corrections in the reasons.

| Row | Was | Now | Backed by |
|---|---|---|---|
| autorun | ALPHA v0.4 | ALPHA v0.5 | Repeated complete runs (12 stages of Town views, route A turns left out, and Route A, two turns over the town, each whole to its pages and untouched, PVR-194; Car on hills, PVR-199; s1 to s8), called by suite programs, and held only by OPEN items (Q87, the hang of Town HUD test, base build; Q101, the freeze of Town views, whole run, 1,024 KB [vc-a], its cause an ESTIMATE). That is the v0.5 wording, the same rule that put user clip at v0.5 on the same suite callers |

Refused:

| Row | Stays | Why |
|---|---|---|
| tile cut | ALPHA v0.5 | A fourth program ran the cut, and there the PVR side failed: the mirror's PVR time unchanged, the frame +3.05 ms (PVR-200). The cause in the code is a FACT: `tile_cut_begin` refuses only when no table is found (`demo/psm/ao/tile_cut.h:106` at e148dd3), and the demo calls `tile_cut_find` once and cuts whatever it found (`demo/pl4nar/src/gfx_pvr.c:255-256`), so with one of the two tables found the cut runs on that one and the other stays uncut; that the mirror rendered through the uncut one is an ESTIMATE. A second known defect beside the net loss of Glow that meets a wall, build c (PVR-192): it holds the row at v0.5 and does not demote it, since a demotion needs a failed repeat with no known cause. A frame gain stays ADVISED. The fix is in the tree after e148dd3: the begins refuse while fewer than `need` tables are found, `need` 2 by default (`tile_cut.h`, Senior; host tested only, not run on a console) |
| psm, psm_raster, psm_pvr | ALPHA v0.5 | Town views, route A turns left out repeats TOWN-119's ground views (route A 58.59 against 57.1, route B 78.83 against 76.8; PVR-195) and times every part of the frame (PVR-196); the sky stages and the turns are new costs, not new proof. Their next step, the OPEN rows closed (OPB's cause, Q77, Q81), is not met: OPB again once a frame on route A and once every second frame on route B (PVR-194) |
| pl4nar | ALPHA v0.5 | Car on hills repeats the lookup (0.96 to 0.97 ms) and the mirror pass (3.27 to 3.32 ms) in its untouched stages (PVR-199), but Q97 (the mirror's PVR the same at every target size) and Q93 (the "largest scene" line is missing again on page 3) stay open |
| pl4nar street demo | ALPHA v0.4 | Repeated (c5, c7, c8, C9T, Car on hills), but it has no client of its own (it is pl4nar's client). The scale has no frame-rate gate; the frame (17.40 to 18.91 ms in the untouched 128 × 64 stages, PVR-199) is a cost, not a hold |
| page kit | ALPHA v0.5 | Eleven text pages and four graphs more agree with their CRCs (Town views, route A turns left out 5, Route A, two turns over the town 2, Car on hills 4; PVR-194, PVR-199); still no target runs `psm_page_test` |

## Re-rank after Glow that meets a wall, build c

Scholar, 2026-11-25, from PVR-189 to PVR-193 (`psm-d1-c.mkv`, one console, built at 7778da8). Parity's second read the same day agrees with the tile cut move, with three corrections now in the row, and differs on D1: both are shown. Lead first held the tile cut at v0.4 because the cut did not pay, then agreed with v0.5: the scale measures how well a technique is proven, not whether it pays.

| Row | Was | Now | Backed by |
|---|---|---|---|
| D1 depth fade | ALPHA v0.3 | **ALPHA v0.4 (Scholar) / v0.3 (Parity)** | Split. Parity: the version counts repeated runs of the same measurement, and the fade's two runs (PVR-172, PVR-190) are in views that PVR-190 says are not a comparison, so this is one comparable run, and the look is not shown (2 %; the hard cut OPEN): v0.3; v0.4 if the owner counts the two views as repeats. Scholar: the row's own next step is met: the look read with the glow across the divider (PVR-191: the fade's change follows the mode when the halves swap; no FAR darkens the middle by 44 %, as designed) and the map pass cut to its tiles (PVR-192). Capped at ALPHA by Q90 (the fade has not been seen removing a hard cut: the plain glow had none in this view) and Q102 |
| tile cut | ALPHA v0.4 | ALPHA v0.5 | A third program (Glow that meets a wall, which ran after Full compare chain on a console and Room shading, four ways), a suite program: 212 passes cut, 0 refused, every table restored; the PVR time follows the tiles kept (0.28 of the time for 0.27 of the tiles, DERIVED). The row's gap "not read: the rewrite cost" is filled, and a known defect holds the row: (a) the +3,930 us of map send is `tile_cut_begin` only; the send timer stops before `tile_cut_end`, so the restore is not in it. (b) The frame is the measured result: +903 us. SH-4 +3,930 and PVR -3,669 sum to +261 us, so about 640 us of the frame change is unexplained (the restore is one candidate, not shown). (c) Cause, ESTIMATE: `tile_cut_valid` reads 6 + 6 × 300 = 1,806 words a table and the save 480, so 4,572 single reads for two tables; its volatile reads read some words twice, up to about 7,200. That is 4,600 to 7,200 reads, 2.5 to 4 ms at BUS-053's 7.2 MB/s (a memcpy rate, not a per-word rate). A wait inside the timed span is the other reading; both untested |

Refused:

| Row | Stays | Why |
|---|---|---|
| user clip | ALPHA v0.5 | The bright tiles of Glow that meets a wall, build c are in the half that is clipped first (PVR-193), but they are not shown to be the clip's (Q102). No move either way until the no-clip stage runs |
| PVR-DMA download | ALPHA v0.5 | The fetch of Glow that meets a wall, build c is right again (PVR-189); Q92 still open |
| page kit | ALPHA v0.5 | Three more text pages and a graph agree with their CRCs (PVR-189, PVR-190); still no target runs `psm_page_test` |

## Re-rank after Room shading, four ways, build j, c8, c9 tiles4 and Town views, whole run, 1,024 KB

Scholar, 2026-11-25, from PVR-183 to PVR-188 (`a04j.mkv`, `c8-sun.mkv`, `pl4nar-c9-hills.mkv` (the C9T disc), `psm-town-vc-a--crashed.mkv`; one console). Parity's second read the same day agrees with the move and every refusal; at Parity's word the user clip row names the suite's split code, and autorun is added to the refusals.

| Row | Was | Now | Backed by |
|---|---|---|---|
| user clip (the suite's split code: `demo/pl4nar/src/demo.c:286`, `gfx_pvr.c:216-217`, `demo/psm/ao/lamp_spike.c:152, 166, 185`; not pvrx) | ALPHA v0.4 | ALPHA v0.5 | PVR-186: stage 16 with the guard OFF, the marks read, CORE 18 not seen, as PVR-155 in Room shading, four ways, build h [ao4-h]. Repeated in this order (s7, then s8 in Room shading, four ways, build j), called by suite programs (Room shading, four ways, the lamp, the street demo's split), held by OPEN only (Q95). v0.5 by the written client rule |

Refused:

| Row | Stays | Why |
|---|---|---|
| tile cut | ALPHA v0.4 | Room shading, four ways, build j was stopped by the pad in stage 17: both cut stages "STAGE NOT REACHED" (PVR-186). The C9T disc has a cut stage but its run was a live drive with no numbers (PVR-188) |
| baked AO | ALPHA v0.5 | A third run of the build agrees (+222 / +265 us, PVR-186), but BETA needs a test that covers it, and Q91's cause is open |
| page kit | ALPHA v0.5 | Three more text pages and a graph agree with their CRCs (PVR-186); still no target runs `psm_page_test` |
| pl4nar, pl4nar street demo | ALPHA v0.5, v0.4 | c8 was driven live with keys pressed throughout (PVR-187) and C9T showed no numbers (PVR-188): no comparison. The lookup and mirror numbers agree with PVR-174 and PVR-175 |
| autorun | ALPHA v0.4 | Town views, whole run, 1,024 KB, a scripted run of 14 stages then pages (`demo/psm/psm_viewcost.h:60-75`), froze in its sixth stage and never reached its pages (PVR-183): Q87 stays open and the freeze is a new open item on the script path (Q101) |
| psm, psm_raster, psm_pvr | ALPHA v0.5 | Town views, whole run, 1,024 KB froze in its sixth stage with no pages (PVR-183): no new cost. The freeze is the town demo's, seen twice now (TOWN-004, PVR-183); it is a known defect of the demo, not of the headers (Q101) |

## Re-rank after s8, Mip level as a depth ramp and Texture filters down a corridor

Scholar, 2026-11-25, from PVR-167 to PVR-182 and VID-016 (`2026-11-25 17-03-40.mkv`, `filtering-bench.mkv`; one console); Parity's second read the same day (blind first, then compared). Where the two differ, both are shown.

**The client rule decides five rows.** The scale says a client is "a program other than the part's own test that calls it as a library (a demo or a suite program)". Read as written, the town counts for psm, psm_raster and psm_pvr, the street demo for pl4nar, and two suite programs for the baked AO: all five are v0.5. If the owner counts only clients outside our demos and suite, those five go back to v0.4, and `ksma_pvr_project` (its client is Shadow chain with polled waits, a suite program) drops from BETA to ALPHA v0.4, leaving BETA 0.

| Row | Was | Now | Backed by |
|---|---|---|---|
| guard | ALPHA v0.2 | ALPHA v0.3 | PVR-182: its drops counted on the console (21 and 38) |
| pl4nar | ALPHA v0.3 | ALPHA v0.5 | PVR-174, PVR-175: a second run (c7); the PVR columns MEASURED; the targets repeat. v0.5 by the written client rule: the street demo calls it (`demo/pl4nar/src/demo.c`); held by OPEN only (Q93, Q97) |
| pl4nar street demo | ALPHA v0.3 | ALPHA v0.4 | PVR-174, PVR-175: a second run |
| D1 depth fade | v0.2 / v0.3 (split) | ALPHA v0.3 | PVR-171, PVR-172: the fade ran, its parts repeated; the look OPEN (PVR-173) caps it |
| page kit | ALPHA v0.5 | ALPHA v0.5 (Scholar's draft BETA v0.6 withdrawn) | VID-016 shows the defect fixed, but no target runs `psm_page_test` (Parity) |
| effect labels | PROTOTYPE v0.1 | ALPHA v0.4 (Scholar) / v0.5 (Parity) | VID-016: a row of its own, eight programs. Split: v0.5's wording names an OPEN item or a known defect as the hold; the hold here is a missing test. Scholar reads that strictly (v0.4); Parity takes v0.5 if a missing test counts. The page kit's row must take the same reading |
| trilinear pair (new) | — | ALPHA v0.4 | PVR-168, PVR-170, PVR-180, PVR-182: two programs |
| mip level probe (new) | — | ALPHA v0.3 | PVR-167 to PVR-170: one run |
| fakeaf bias code (new) | — | ALPHA v0.2 | PVR-180: its cost only |
| baked AO | ALPHA v0.4 | ALPHA v0.5 | PVR-176 (Room shading, four ways, build i repeats build h), PVR-179 (the town walk, AO 1 BAKED): repeated in s3, s6b, s7 and s8, called by two suite programs, held by OPEN only (Q91's cause, Q86). Parity's read; Scholar's draft kept v0.4 |
| psm, psm_raster, psm_pvr | ALPHA v0.4 | ALPHA v0.5 | Repeated in every town run (PVR-108 onward), PVR-179 again; the town is a demo that calls the headers (`demo/psm/psm_scene.h`); held by OPEN only (PVR-121, Q77). The written rule, applied as Parity read it; the earlier "a client outside the town" was not in the rule |

Not moved, and why:

| Row | Stays | Why |
|---|---|---|
| sss, bloom: rings | ALPHA v0.3 | Lamp with a lit shade, build d, was stopped by the pad at stage 2, before the lamp's stages (PVR-177): no second run of either |
| pool | ALPHA v0.2 | The blob stage in Street car demo c7 was TOUCHED (PVR-175); its cost is still not isolated |
| spark | PROTOTYPE v0.1 | The halos ran again in c7's night stages; still no row names them |
| tile cut | ALPHA v0.4 | The cut stages of Room shading, four ways, build i did not run (PVR-176) |
| user clip, split divider | ALPHA v0.4, v0.2 | The guard marks of Room shading, four ways, build i were not read; the divider was not moved (PVR-176) |
| autorun | ALPHA v0.4 | Town HUD, no debug box did not run again (PVR-179): Q87 open |
| PVR-DMA download | ALPHA v0.5 | Two more right copies: the one in Mip level as a depth ramp and the fetch of Glow that meets a wall, build b (PVR-167, PVR-171); Q92 still open |
| hen rays | ALPHA v0.4 | Not run in s8 |
| KOSMOS Maths rows | as they were | No new rows |

## Parity's re-rank

Parity re-ranked every row from the same ledger, 2026-11-25. Parity's own note: not fully blind (an earlier review file and one search showed two of the draft's ranks), so every row where the two differed was checked against the ledger before it was settled.

| Row | Scholar's draft | Parity | Settled | Why |
|---|---|---|---|---|
| KOSMOS Maths, as a whole | ALPHA v0.3 | PROTOTYPE v0.1 | PROTOTYPE v0.1 | The weakest-claim rule: most of its kernels have no console row |
| guard | ALPHA v0.3 | ALPHA v0.2 | ALPHA v0.2 | PVR-080 and PVR-081 are FACT from README; PVR-161's zero does not show it acting |
| bloom: rings | ALPHA v0.2 | ALPHA v0.3 | ALPHA v0.3 | SH4-083 times the halo loop in Lamp with a lit shade, which uses the library's rings; not the library call alone: a row of its own |
| sss | ALPHA v0.2 | ALPHA v0.3 | ALPHA v0.3 | SH4-083 times the shade loop in Lamp with a lit shade, which calls the sss maths and normalises; not the library call alone |
| warp | ALPHA v0.2 | ALPHA v0.3 | ALPHA v0.3 | BUS-004 times the draw calls alone |
| `ksma_xmtrx_project_point3_batch` | ALPHA v0.3 | ALPHA v0.4 | **both shown** | Two runs (rule) against "measured slower than what it replaces" |
| D1 depth fade | ALPHA v0.2 | ALPHA v0.3 | **both shown** | Its parts have rows; the fade itself has not run |

Every other row agreed, after Parity rechecked pl4nar, pool, bloom rings, sss, `ksma_pvr_project`, the three psm rows, user clip, PVR-DMA, page kit, tile cut and baked AO against the ledger. Parity's host check the same day: `make -k test` exit 0, all 34 test programs passed (binaries already up to date, not a fresh build).

## Needs a demo or benchmark

Every part still at v0.10 needs a program that runs it on a console. Nothing here is a measurement: each row says what the test is and which existing program could carry it. A part moves to v0.50 when the owner has run it.

| Part | Test that takes it to v0.50 | Demo that could carry it |
|---|---|---|
| blade | draw the blade on screen on a console | `demo/main.c` (the demo disc) as a row, or the lamp program |
| holo | draw a translucent body with the breathing core on a console | the hero demo (`demo/psm/hero`), a body with a chest |
| bloom: blade glow | draw the ribbon and tip disc beside a blade on a console | the same program as blade |
| trail | call it: the disc includes the header and never draws it | `demo/main.c`, a live row |
| focus | draw the blurred map and mask on a console | `demo/main.c`, a live row |
| visor | draw a look on a console | `demo/main.c` or the torch walk, a live row |
| uvwarp | offset a mesh's texture coordinates on screen | `demo/ocean.c` (water texture)  |
| bolt | draw the strands on a console | `demo/matchlight` or `demo/ocean.c`, a storm shot or row |
| timebase | draw the banded frame texture (`sh4der_ca_channel_rows`) on a console | `demo/main.c`'s ca row or `demo/matchlight` |
| ao | run the crease bake or the cavity cue in a program | a bake in the ao4 scenes or the town; the baked AO that already runs is aobake and aomesh, not this header |
| boxfig, skate (`sh4der_boxfig.h`, `sh4der_skate.h`) | the owner plays the skater demo (disc s16) | `demo/skater` itself |
| boxfur, chase, critter (`sh4der_boxfur.h`, `sh4der_chase.h`, `sh4der_critter.h`) | the owner plays the cat-and-mouse demo (disc s16) | `demo/fur/catmouse` itself |
| music (`sh4der_music.h`) | the owner boots the suite disc (s20) with the menu music on | the suite menu (`demo/psm/suite/suite_menu.c`) itself |
| shake, impact (`sh4der_shake.h`, `sh4der_impact.h`) | the owner plays a demo with an impact burst and a rocket | none yet; a first-person demo with a gun (new demo needed) |
| dofmip (`sh4der_dofmip.h`) | pick a mip bias from distance in a program and read the level back | the corridor spike (`demo/psm/corr`), which already runs fakeaf |
| colour (`sh4der_colour.h`) | switch `PSM_COLOUR_GROUND` on in a town build and run it; no run with it on is recorded (the owner is not sure it has run) | the town (`demo/psm/psm_dc.c`, `turncost/build.py --cground`) |
| viewcull (`sh4der_viewcull.h`) | switch `PSM_PLACE_GROUND` or `PSM_PLACE_SPHERE` on and run it; no run with either on is recorded (the owner is not sure it has run) | the town (`demo/psm/psm_scene.h`, `turncost/build.py`) |
| KOSMOS Maths kernels other than the two timed | a console bench of each against its C form | `bench/bench.c` and `demo/psm/bench` |

## Version claims, resolved

The old numbers in `README.md` and the headers, each resolved by the README scale (2026-11-30). Rows marked FLAGGED await the owner.

| Old claim | Applies to | Resolved |
|---|---|---|
| v1.00 ("used in a released game") | core, blade, holo, bloom | **FLAGGED.** Nothing in the repository says a released game used any of them. Set by what has run: core v0.50 (matchlight, the street demo and the ao spikes call it), bloom rings v0.50 (the lamp program), blade, holo and the bloom blade glow v0.10 (no program shows them: "Glowing tubes" and "Inner light" are in `suite_14.json`'s "not in the menu"). Matchlight is a film, not a game. The owner says which, if any, a released game really used |
| v0.50 ("runs on screen on the demo disc"): the nine | look, frame, taa, glow, torch, ca, shafts, water, sss | v0.50 each: the demo disc, the ocean, matchlight and the lamp program run them. taa, glow (god rays) and shafts are v1.00 by the owner's call (2026-11-30) |
| v0.50 | cloudvolume | v0.50: `demo/cloudvolume.c` is a demo the owner has run (her rule: every demo in the repository has been played on a console) |
| v0.10 | warp, trail, lens, focus, visor, ao, guard, uvwarp, spark, pl4nar, pool, psm, psm_raster, psm_pvr, bolt, motes, deform, mist, rise | v0.50: lens, guard, spark, pl4nar, pool, psm, psm_raster, psm_pvr, motes, deform, mist, rise (run in programs she has run). v0.10: trail (included, never called), focus, visor, ao, uvwarp, bolt (no program). warp v0.50 **FLAGGED**: the h2 bench ran its calls on a console, but no demo shows it |
| v0.1 | film | v0.50: matchlight |
| v0.1 | timebase | v0.10: no program |
| v0.1 | hexheat | v0.50: the heat haze street demo, approved by the owner 2026-11-26 and in suite 14 |
| v0.05 | pvrx | v0.50 **FLAGGED**: the woken wait ran in the waitpoll test (wp7) and the demos use it; the other functions have no row |

## Out-of-date lines found while ranking

Facts in other documents that the ledger or the code contradicts, found by Scholar and Parity. The wiki's own were fixed the same day; the rest are listed for whoever owns the file (`AGENTS.md` is the owner's).

Fixed in the wiki:

- `wiki/effects/README.md` gave pl4nar "no (one emulator figure only)" for a console cost; pl4m c5 measured its lookups (PVR-160).
- `wiki/effects/pl4nar.md` said no time was measured on a console; it now has the lookups and the targets (PVR-160, PVR-161) and the mirror pass's SH-4 share (DERIVED).
- VID-001 gave 320 × 240 as 160 KB without the whole tile rows (320 × 256), as `include/sh4der_ca.h:12` has them.
- Struct sizes on the effect pages, from Parity's host `sizeof` probe: `effects/blade.md` (156 and 160 B), `effects/water.md` (28 B a wave, its open item answered), `effects/mist.md` (68 B), `effects/psm.md` (80 B).
- `effects/bloom.md`'s open item (is `src/sh4der_bloom.c` PVR drawing?): answered, maths only.

Outside the wiki, not edited:

- `AGENTS.md` (the `sh4der_psm_raster.h` and `sh4der_psm_pvr.h` lines) says nothing has run on a Dreamcast; the town calls both and has run on the console many times (rows above).
- `AGENTS.md` and README: the demo disc "shows every effect as a row"; it shows six (the demo disc row).
- `AGENTS.md`: `src/sh4der_bloom.c` is described as KallistiOS PVR drawing; the file has no KallistiOS or PVR include and calls itself maths only.
- `demo/pl4nar/README.md:13`: the status line predates pl4m c5 (PVR-160, PVR-161).
- README struct sizes, by Parity's size probe on the host (no pointers in these structs, so the SH-4 sizes match; not a console result): the blade frame 156 B and params 160 B (README:256 says 144 and 136), a water wave 28 B (README:1155 says 24), mist 68 B (README says 64), the psm map 80 B (README says 76).
- pvrx is in `AGENTS.md` and its header (v0.05) but not in README's effect table.
- normalmap is v0.50 (runs in the torch walk) and has no host test in `test/`.

## Related

- [Hardware ledger](../hardware/README.md): where every label's evidence lives
- [Effects index](../effects/README.md): one line an effect
- [Recommended limits](../limits/recommended-limits.md)
- [Frame budget: practices](../limits/frame-budget.md): what each part costs a frame
- [Open questions](../open-questions.md): the OPEN items that cap the ALPHA rows
