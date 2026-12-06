---
title: "Heat haze reference: floating hexagons, measured from a video"
tags: [research, heat, haze, reference, car]
updated: 2026-12-06
sources: [the owner's reference video (kept outside the repository), demo/pl4nar/src/heat.h]
---
# Heat haze reference: floating hexagons, measured from a video

**What you will learn:** what the heat haze in the owner's reference video does, pixel by pixel: how big its hexagons are, how they move, how far they shift the picture, and where on the screen the haze sits. These are the numbers to match when reworking `demo/pl4nar/src/heat.h`.
**For:** whoever reworks the street demo's heat haze, and the owner.

> **What shipped is different.** The street demo's heat haze, version 2 (`demo/pl4nar/src/heat.h`), is a smooth wobble of less than a pixel (0.7 px up and down, 0.35 px sideways), not hexagons. The owner approved it from pictures rendered on a host computer (not the console) on 2026-11-25. We also built an earlier hexagon effect to this note's numbers: a few floating hexagons that pop on and off, each with a shift chosen at random ten times a second. The owner judged it wrong on 2026-11-26, because scattered popping tiles are not the look she wants. The library's hexagon effect is now a lattice of hexagons fixed on the screen and moved by a smooth wave, built from the owner's own formulas: [Heat haze hexagons [hexheat]](../effects/hexheat.md). This note stays as the record of what the video shows.

## The source

- **The video.** It is the owner's reference video of a driving game's heat haze. It stays outside the repository, and the game is not named here.
  - It is 640 × 480, 30 frames a second, 51.1 s long and 1,533 frames, encoded as H.264 at about 1.09 Mbit/s.
  - **Frames 1 to 3 and frames 1,531 to 1,533 are a still of the scene.** The camera is parked. The view is a road leading to a wall, a gantry, banners, trees and a mountain, with distant cars at the road's far end.
  - Every frame between those is black, except where the picture differs from that still. So the video shows the haze as a difference against the still (ESTIMATE: we do not know how the video was made).
  - That reading fits the evidence. The logo stays lit for up to 5.9 s in a row, which a frame-to-frame difference would not show (MEASURED). The lit edges line up with the still's own edges.
- **New pictures 10 times a second.** The content changes only on every third frame. There are 509 distinct haze pictures, one every 0.1 s (MEASURED). Whether the effect itself steps at 10 Hz or only the capture does is OPEN. Below, **one step is 0.1 s**.
- **Method.**
  - We extracted every frame, and skipped none.
  - We tracked the hexagons in rows 110 to 200, above the dense band, where they stand apart from each other. From one step to the next, a hexagon was matched to the nearest one within 6 px.
  - We measured the shift on clean edges of the still picture. Where the haze shifts the picture across a sharp edge, the difference shows up as a bright stripe. The stripe's width is the shift, measured across the edge (along the edge's normal).
  - We also tried fitting one whole shift to each 8 × 8 block of pixels, and dropped it. It explained only 45 % of the difference, and its answers drifted to wherever the edge of the search window was.
- **Limits of this video.**
  - The difference is an absolute value, so the sign of a shift (up or down, left or right) cannot be read.
  - The video's compression adds about 1 level of noise.
  - A flat area (sky, road) shows no difference whatever the shift is, so the haze can be seen only where the scene has detail.

## The numbers

Each figure is MEASURED from this one video unless it says otherwise. A "ring" is a hexagon's outline as it shows up in the difference pictures.

| What | Figure | How |
|---|---|---|
| **Shape** | Flat-topped hexagons: flat top and bottom edges, with points at the left and right | Crops of the six longest-tracked rings, enlarged 10 times |
| **Size** | 14 px wide (half of them 13 to 20 px) and 13 px tall (10 to 14 px). That is about **2.7 to 2.9 % of the screen's height** and 2.2 % of its width | The extent of each ring, over 339 tracks of 5 steps or more |
| **How many** | About 20 hexagons per step in rows 110 to 200 alone. In the dense band, a strong edge pixel at row 208 is inside a hexagon 27 % of the time | A count of the blobs; one edge row over 509 steps |
| **Drift** | **Upward, about 0.2 px per step (2 px per second)**; half of the tracks are between 0.11 and 0.33 px per step. Sideways drift is about 0 on average, but each track leans its own way: half are between -0.14 and +0.11 px per step, so the paths lean up to about 35° either side of vertical | A straight-line fit to each track |
| **Wobble** | 0.6 px on average about each track's straight line | The leftover from the fit |
| **Lifetime** | A median of 1.7 s; a quarter live longer than 3.4 s; the longest lives 11.7 s. A track can break and restart, so these are lower bounds (ESTIMATE) | The lengths of the tracks |
| **Fade** | None seen. A ring's brightness stays the same over its life (44, 44, 45, 45 and 47 levels for each fifth of its life), so hexagons appear and go at full strength (ESTIMATE: the brightness is the shift times the local contrast, not the shift alone) | Ring brightness by age |
| **Shift size** | **1 to 5 px, median 2 px** vertically (mean 2.8, 90 % at or under 5). Sideways it is also a median of 2 px (mean 2.6, 90 % at or under 4), but that comes from only 3 clean vertical edges, so it is weak | 5,136 stripe widths on 48 horizontal edges; 290 on 3 vertical edges |
| **Shift direction** | These numbers show no clear preference between vertical and sideways. The sign is unknown, because the difference is an absolute value | As above |
| **Shift over time** | The shift under a hexagon changes from step to step. Between two steps, the stripe width at the same edge pixel stays the same in 30 % of cases, changes by 1 px in 38 %, by 2 px in 19 % and by 3 px or more in 13 %. A hexagon itself moves only 0.2 px per step, so the change is in the shift: **each hexagon's shift flickers every 0.1 s** (compression noise is part of the 1 px changes: ESTIMATE) | One edge row, 15,938 pairs of steps |
| **Inside a hexagon** | Not clearly uniform. Along one long edge, the stripe width holds steady over some runs of 10 to 15 px (6 6 6 6 6 6) and ramps up over others (1 2 3 3 3 4). Both are seen; OPEN | The stripe widths along row 208 |
| **Where on screen** | **A band from row 282 up to about row 130** (59 % to 27 % of the height, counting down from the top), across the whole width. The bottom edge is sharp: on the left, the mean difference falls from 13.3 to 1.0 between rows 270-279 and rows 280-289, where the scene's detail is the same. The top fades. On the left mountain, whose detail is even, the difference for each unit of detail is 2.0 at row 190, 0.98 at row 180, 0.65 at row 160, 0.43 at row 140, 0.13 at row 130 and 0.04 at row 120. The haze is densest between rows 190 and 280 | The mean difference over 509 steps, by rows and by columns |
| **Its place in the scene** | The band sits on the distant scene above the road's far end: the wall, the gantry, the banners and the trees. Its bottom edge is at the wall's foot, just above the distant cars (rows 298 to 312) and the road | The still |
| **Near objects** | Not testable, because no near object is in view (there is no player car on screen). The road and its white stripe (rows 330 to 420, strong edges) show no difference at all | The mean difference |
| **Colour and blur** | No general tint: on flat pixels, 90 % show no difference (the 90th percentile is 1 level). The lit edges carry the scene's own colours. About 2.7 % of flat pixels differ by more than 20 levels; some of these are bright filled discs, which are OPEN. Blur cannot be told apart from the shift in this video: OPEN | 16 % of the band's pixels are flat (no step over 4 levels within 6 px) |

## What it means for `heat.h` (ESTIMATE)

The current `heat.h` (version 2) copies a window of the frame, 256 × 32 pixels in size and taken 70 m ahead of the eye (`HEAT_TW`, `HEAT_TH`, `HEAT_DIST`), and draws it back through a mesh of 32 × 4 cells, each 8 × 8 pixels (`HEAT_NX`, `HEAT_NY`). The samples of that mesh drift 0.35 px sideways and 0.7 px up and down (`HEAT_AMP_X`, `HEAT_AMP_Y`), along two slow waves: one 96 px long that turns 0.55 times a second, and one 64 px long that turns 0.85 times a second (`HEAT_WAVE_1`, `HEAT_HZ_1`, `HEAT_WAVE_2`, `HEAT_HZ_2`). The window reaches 22 pixels above the road's far end (`HEAT_BAND_UP`). The reference is different in kind:

- **Pieces, not one smooth wave.** The reference has separate flat-topped hexagons about 14 px wide (3 % of the height). Each one shifts what is under it by 1 to 5 px (median 2), and each hexagon's shift changes every 0.1 s.
- **Motion.** The hexagons rise about 2 px per second, each leaning its own way. They live about 2 s, and they appear and go without a fade.
- **Placement.** The haze is a band sitting on the horizon. Its bottom edge is sharp at the road's far end, and its top fades out over about 150 px. It is thickest near the horizon and covers the full width.
- **On the PVR.** Copy one window as today, but draw it as small hexagon fans (6 triangles each) with the texture coordinates shifted for each hexagon, in place of one wandering mesh. The drawing would cost a few hundred vertices. The copy stays as it is. For comparison, version 2's mesh sends 264 vertices a frame and its copy reads 8,192 pixels of the frame (both ESTIMATE, from the header's cost block).

## Pictures

The reference pictures were moved to the Recycle Bin and can be restored from there. They were kept outside the repository, so none of the video's frames are in it.

## Related

- [Frame budget, section 6](../limits/frame-budget.md#6-the-car-demo-practices-so-far): the heat haze's cost (ESTIMATE)
- [Depth shading ideas](depth-shading-ideas.md): X56, the window copy as a general tool
