---
title: Test scenes and what they measured
tags: [limits, scenes, shadows]
updated: 2026-12-06
sources: [demo/psm/TOWN_STORY.md, demo/psm/TOWN_MOCKUP.md, demo/psm/DC_MOCKUP.md, demo/psm/psm_scene.h, demo/OCEAN.md]
---
# Test scenes and what they measured

**What you will learn:** which demo scenes exist, what each one is for, and every console number read from them so far.
**For:** anyone comparing their own scene's cost with ours, and anyone running a demo disc.

## The town (shadow demo)

The town is an invented market square in an English town of about 1420, at 52.2° N, on a September afternoon (`demo/psm/TOWN_STORY.md`). The art is a CC0 (public domain) modular village kit with 22 flat colours and no textures, and the sky is a CC0 HDR image (`demo/psm/CREDITS.md`).

- **Layout:** an open square 24 m across, with a hall to the north, a tavern to the west, four stalls, a well and a market cross. A church tower, 6 × 6 × 24 m, stands to the south-west. The ground is a grid of 1.5 m cobbles (`TOWN_MOCKUP.md:64-79`).
- **People:** up to 8 people and 4 hens, drawn as grey placeholder blocks.
- **Budget (targets, not measured):** about 13,900 triangles for the whole scene, 8,000 to 12,000 of them on screen, and 1,500 to 2,500 shadow casters (objects that cast shadows) (`TOWN_STORY.md:190-221`).
- **Controls:** three on-screen tabs (SHADOWS, SUN & TIME, VIEW), six presets, three shadow methods called routes A, B and AB (route A has the PVR draw the shadow map, route B has the SH-4 fill a depth map), shadow map sizes from 64 to 512, and a draw distance from 5 m to infinite (`demo/psm/psm_scene.h:107-124, 585-598`).

### Console numbers

The numbers come from eight photographs of the on-screen display (the HUD), taken on one console on 2026-11-25. The files run from `logs/benchmarks/older/PXL_20261125_070114152.jpg` to `..070131888.jpg`, and each photo has one row in the [PVR ledger](../hardware/ledger-pvr.md#town-scene-hud-photos) (PVR-108 to PVR-115).

All eight photos show the same view:

- the camera at x 0.7, z −3.5, with heading 50° and pitch −17°;
- the in-game clock at 14:18 to 14:19, running at ×1;
- the sun at 219° / 25° (azimuth and elevation; 218° / 25° on the first photo);
- a 256 × 256 shadow map;
- draw distance INF (infinite), with every object casting a shadow;
- 8 people and 4 hens.

No build tag is visible on screen.

Each route was run with a uniform shadow map (an ordinary map) and with a PSM (perspective shadow map, a map warped to spread its texels more evenly).

| Route | Map | SH-4 ms | PVR ms | TA vertices | fps | Triangles drawn |
|---|---|---|---|---|---|---|
| A (PVR draws the map) | uniform | 13.3-13.6 | 15.9 | 27,031-27,075 | 18 | 1,051-1,055 of 1,162 |
| A | PSM | 13.5-13.6 | 15.9 | 27,023-27,075 | 18 | 960-961 of 1,162 |
| B (SH-4 depth) | uniform | 40.2 | 7.1 | 15,142 | 14 | 1,069 of 1,162 |
| B | PSM | 43.9 | 7.1 | 15,142 | 13 | 869 of 1,162 |
| AB stub (SH-4 fill, 1 frame late) | uniform | 87.3 | 7.2 | 15,142 | 8 | 1,058 of 1,162 |
| AB stub | PSM | 87.9 | 7.0 | 15,142 | 8 | 840 of 1,162 |

Everything in the table is MEASURED, read straight from the HUD, in one run. The PVR time is what `pvr_get_stats` reports for one frame sampled each second, and the SH-4 time is the sum of four timed parts. Where a cell shows a range, it covers the two photos for that route and map: PVR-108 to PVR-111 for route A, PVR-112 and PVR-113 for route B, and PVR-114 and PVR-115 for the AB stub. TA vertices are the vertices sent to the tile accelerator, the part of the PVR that takes the triangles.

What the table shows:

- **Route A's PVR time (15.9 ms) is about 8.8 ms above route B's (7.1 ms; the difference is arithmetic).** That is the map pass plus the full-screen shadow layer. The layer alone is about 3.1 ms (PVR-002); the rest is OPEN.
- **Route B's SH-4 time (40 to 44 ms) does not fit 30 fps** in this view.
- **The AB stub is not route AB.** It fills the map on the SH-4 in place of the PVR, so its 87 ms says nothing about the real route.
- **Route A runs at 18 fps although neither the SH-4 nor the PVR takes anywhere near 55 ms a frame.** Where the frame goes is OPEN.

![Where the 16.7 ms goes in the town, route A, one view](../images/frame-budget-town.svg)

What the picture shows (the town, route A, one view, one console):

- The SH-4 takes 13.3 to 13.6 ms and the PVR takes 15.9 ms (MEASURED, read from the HUD). Both are under 16.7 ms, yet the frame runs at 18 fps, which is about 55.6 ms a frame.
- The PVR's 15.9 ms splits into: the scene, 7.1 ms (MEASURED on route B, which draws the same scene); a map pass, about 3.2 ms; a shadow layer, about 3.1 ms (both ESTIMATE); and 2.5 ms that is OPEN, not yet explained.
- The SH-4's transform and send take about 5.6 to 6.7 ms (ESTIMATE from unit costs). The rest of its time is not broken down.
- No G2 work (traffic on the bus that reaches sound RAM) is in the frame.
- The wait that makes the frame long has not been timed in the town. In Shadow chain with measured edges [c4b] the same kind of wait sat in the three render-done waits, about 36 of 39.2 ms (MEASURED, one console). The cause was found in Shadow chain with polled waits [c4g] (Q53 CLOSED, PVR-117, MEASURED, one run): KallistiOS's sleeping `pvr_wait_render_done` wakes on the 100 Hz tick, and when polled that test's frame fell from 39.9 to 23.3 ms. When these photos were taken, the town used the plain sleeping wait (FACT, from the code at the time), so it may have lost up to 10 ms a pass (ESTIMATE). The town program now turns the pvrx hook on, so its wait is woken at once; its sleeping-against-woken run has not been run on a console (NOT RUN). Even with the event polled in that test, 1 frame in 5 still took about 26.5 ms (OPEN, Q69).

How many shadow-map texels (the map's own pixels) fall on each screen pixel, at 4, 10, 25 and 60 m from the camera, from the same photos:

- route A uniform: 24.7-24.8 / 7.0 / 1.8 / 0.5; route A PSM: 13.6-13.7 / 5.2 / 2.4 / 1.5;
- route B uniform: 29.1 / 8.2 / 2.2 / 0.6; route B PSM: 3.3 / 2.2 / 1.8 / 1.6.

The PSM spreads the map's texels much more evenly with distance.

The TA line of the same photos is explained in [VID-011](../hardware/ledger-video.md).

**An earlier figure** comes from a different view and is MEASURED by relay (someone passed it on, and the photo's file name is OPEN). It is from build a3 of Town HUD, another view: camera at x −1.7, z −11.8, heading 337°, route A, map 256. It read 28,699 TA vertices, SH-4 22.6 ms, PVR 16.0 ms and 25 fps (`demo/psm/TOWN_NOTES.md` TOWN-001; `THESIS_SH4_SHADOWS.md:45-65`). The owner's HUD photo was relayed without a file name (errata O5).

**Band counts for the compare chain (c4) on the town (ESTIMATE, from the host; `demo/psm/TOWN_NOTES.md` TOWN-051 to TOWN-055).** No console has run c4 on the town. A counting program run on the host (a PC) says the whole static town would need 44,577, 26,969 and 18,097 band vertices when the bands are 1, 2 and 4 codes wide. The boot view would need 11,146, 7,090 and 5,174, and only the movers' ground patches would need 864, 460 and 260. In c4's measured scene (PVR-100) the same three counts were 2,464, 1,288 and 692. Scaled by c4's measured mask passes, the visible static bands alone would take 12 to 33 ms (TOWN-053, ESTIMATE). The notes recommend baking static shadows onto static surfaces once, ahead of time, and running c4 for the movers only (TOWN-055; the [T4 idea](../shadows/bump-compare-chain.md#idea-a-cached-static-map-plus-small-mover-maps-t4-estimate--open)).

![Band counts under c4's rules, as a picture](../images/town-band-counts.svg)

The picture shows the same band counts. The town counts, and every cost worked out from them, are host ESTIMATEs (TOWN-051 to TOWN-055). That is why the static shadow goes to a bake and c4 runs for the movers only.

![The static bake split, as a picture](../images/static-bake-split.svg)

What the static bake split picture shows (ESTIMATE, from the host, TOWN-060 to TOWN-067):

- Static casters (objects that never move and cast shadows) on static receivers are baked once for each sun position, at load time. The models get one byte per vertex and the ground gets a 256 × 256 lightmap, which come to 8,697 B + 64 KB (sizes FACT, taken from the counts). The bake needs about 169,000 ray-triangle tests, which is about 0.04 s at an assumed 50 cycles a test, and after that it costs nothing in each frame.
- The movers' shadows go through c4 on 12 ground patches (the mask pass takes about 1.1 to 4.1 ms).
- The share of model vertices in shadow depends on where each ray starts. At 14:00 it is 41.6 % when rays start 0.05 m out, against 28.5 % when they start from 0.3 m + 0.5 m, with the screen mesh counted as casters. Which is right is OPEN.

Other town findings are kept in `demo/psm/TOWN_NOTES.md` in ledger form: the video memory free after loading (VID-012), one crash with no message while turning (TOWN-004), and a shadow map at 64 × 64 whose shadows swim, that is, crawl across the ground (TOWN-006).

## The field (first shadow scene)

The field is a ground drawn as a polar grid (rings and spokes), graded, with ten poles standing 4 to 44 m ahead, a 1 m checker pattern on the ground, and two cows from a CC0 model called "Spot", cut down to about 400 triangles each (`demo/psm/DC_MOCKUP.md:119-126`; `psm_scene.h:1-35`). The eye is 1.7 m high and the vertical field of view is 60°. The field is used to render pictures on the host (`make psm-demo`). No console numbers are filed for it.

## The ocean (water demo)

The ocean is a sunset sea, and it is its own program (`make ocean`). Its menu rows switch swell, ripple, transmission, reflection, the soft character shadows (SH4DOW) and bloom on and off while it runs. The water mesh runs from 400 to 23,040 triangles (`demo/OCEAN.md`).

- **Status:** it runs on a real Dreamcast (`demo/OCEAN.md:5`, 2026-11-18). A steady 33.3 ms frame has **not** been measured.
- **QUALITY preset:** every row on, 23,040 water triangles (11,737 vertices).
- **PERFORMANT preset:** the soft character shadows off, 2,016 triangles (1,073 vertices). Bloom is the first row to turn off if a frame still takes more than 33.3 ms.
- **TA data for each frame:** an ESTIMATE only (`OCEAN.md:180-188`), from 15 KB plus 77 KB of sky at 390 triangles, up to 885 KB plus 77 KB at 23,040 triangles.
- **Cost of updating the scene:** known only as ratios between plain-C versions timed on the host, not as console times.

## The street (planar reflection demo)

The street is `demo/pl4nar`: a car on a street, drawn with a mirror pass (the world drawn upside down into a small texture), a reflection layer, pools of light on the ground and halos round lamps. Its cost table (`demo/pl4nar/AGENT_WORKFLOW.md:60-71`) has no console numbers yet.

## Related

- [Budgets](budgets.md)
- [Frame budget: practices](frame-budget.md)
- [Recommended limits](recommended-limits.md)
- [PSM routes](../shadows/psm-routes.md)
