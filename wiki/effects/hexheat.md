---
title: "Heat haze hexagons [hexheat]: a honeycomb of small hexagons that shimmers over a hot far view"
tags: [effect, hexheat, heat-haze, render-target, screen-to-world]
updated: 2026-12-06
sources: [include/sh4der_hexheat.h, test/hexheat_test.c, README.md "The hexheat effect", demo/pl4nar/src/heat_hex.h, demo/pl4nar/src/demo.c, demo/pl4nar/host/heat_hex_test.c]
---
# Heat haze hexagons [hexheat]: a honeycomb of small hexagons that shimmers over a hot far view

**What you will learn:** how to make heat shimmer over a far view with a honeycomb of small hexagons that stay in place and move a little, where the far picture under them comes from, and how to place the honeycomb in the world.

**For:** a programmer who wants heat shimmer over a hot far view (a road, a runway, a desert horizon) on the PVR, without copying the screen.

> **In plain words.** Hot air over a far road makes the far picture wobble. Here the far part of the picture is cut into a honeycomb of small six-sided tiles. Each tile keeps its own place and is only nudged a little, by about a quarter of its size and never by a third, by a slow, smooth wave that drifts up through the honeycomb. Tiles along one stripe of the wave move together. No tile leaves its place, and nothing is rolled at random. Each tile is judged at the spot in the world it shows, so the haze is strongest low down and far away.

## What it looks like

A far part of the picture, the road and the far houses and sky, seen through a honeycomb of six-sided tiles. Each tile carries the picture that is under it, and it slides a little. Along a stripe the tiles move together, across the stripes they move differently. Near the bottom of the far view the shimmer is strongest, and it fades up toward the sky. Nothing nearer than the cut shimmers, because it is not in the far picture the tiles carry.

## How to add it

The library does the maths and gives you the vertices. You draw the far world into a band of a render target that you already fill every frame, then draw the tiles over the screen.

**At load:**

1. Include `sh4der_hexheat.h`. Keep one `sh4der_hexheat_t` for the whole run and zero it with `sh4der_hexheat_reset(&x);`. Also keep one `sh4der_hexheat_view_t` (the frame's camera) and a vertex array of `SH4DER_HEXHEAT_CELLS_MAX * 6` entries of `sh4der_hexheat_vtx_t`.

**Each frame, the camera and the ground:**

2. Make the camera: `sh4der_hexheat_view_look(&view, eye, target, up, fov, screen_w, screen_h);`. `fov` is the vertical field of view in radians. It returns 0 when the camera has no direction. Then give the ground: `sh4der_hexheat_view_ground(&view, n, d, sheet, near_cut);`, where `n` is the ground's unit normal (up), `d` is the plane's offset so that dot(n, p) = d, `sheet` is the distance in metres ahead where the haze stands, and `near_cut` is the distance in metres where the band's near edge is. `0 < near_cut < sheet` must hold. If either call returns 0, draw no tiles this frame.

3. Put the camera's turn and travel into the scroll, from the second frame on: `sh4der_hexheat_follow(&x, &view, g_before, eye_before);`. `g_before` and `eye_before` are the previous frame's `view.g` and `view.eye`. Copy them at the end of each frame. Skip this on the first frame. A turn slides the pattern with the far picture, and driving forward streams the pattern toward the camera.

**Each frame, the band:**

4. Find the screen position of the sheet's foot: the point on the ground at the sheet's distance, on the middle of the view. Put it on the screen with `sh4der_hexheat_world_to_screen(&view, p, &sx, &sy);`. (The street demo projects that point with its own projection rows: see `hex_prepare` in `demo/pl4nar/src/demo.c`.) Then call `sh4der_hexheat_band(sx, sy, &x0, &y0);`. It gives the top left corner of the band on the screen, in whole pixels. It returns 0 only for an anchor that is not a number or lies far outside the screen (beyond -4096 to 8192 pixels). `sh4der_hexheat_mesh` returns 0, and draws nothing, when the band's part on the screen is narrower than one hexagon or shorter than two hexagon radii.

5. Draw the far world into the band. The band is a 256 x 128 region of a render target you already fill (`SH4DER_HEXHEAT_BAND_W` by `SH4DER_HEXHEAT_BAND_H` texels, one texel to a screen pixel). Draw it in a pass that already runs, with the screen's camera and the same projection, and cut what is nearer than `near_cut`. Include everything the screen shows beyond the cut, translucent layers too (a far shadow, smoke, a light's glow), because each tile replaces what is under it with the band.

**Each frame, the tiles:**

6. Build the tiles: `unsigned n = sh4der_hexheat_mesh(&x, &view, seconds, gate, x0, y0, verts, SH4DER_HEXHEAT_CELLS_MAX, &peak);`. `seconds` is the time since the start of the run, `gate` is 0 to 1 (0 turns the heat off, 1 is full strength), and `peak` may be NULL. The call returns how many tiles it wrote. Each tile is 6 vertices in strip order: triangles (0, 1, 2), (1, 2, 3), (2, 3, 4) and (3, 4, 5).

7. Each vertex has `x, y` (the screen position, where the tile is drawn now) and `u, v` (the pixels from the band's top left, where its picture is). Turn `u, v` into a texture coordinate: add the band's place in the target and divide by the target's size.

8. Draw the strips on the translucent list, after the far translucent polygons and before the nearer ones. No blend, bilinear filtering, depth tested at the cut's depth, and no depth write. Culling off. The street demo uses its own heat material for this (`hex_draw` in `demo/pl4nar/src/demo.c`).

**Variant: the screen pick.** The same ray-to-ground step is useful on its own. `sh4der_hexheat_screen_to_ground(&view, sx, sy, p, &dist)` gives the world point under a screen point, as a strategy game does for the mouse. It returns 0 when the ray never lands. `sh4der_hexheat_screen_to_haze(&view, sx, sy, &hit)` gives the point the haze uses for a cell: the ground when the ray lands before the sheet, else the point where it crosses the sheet, with `hit.h` the height over the ground.

## Variants

- **The screen pick**: the ray-to-ground step for a mouse pick or a haze point, described under How to add it (Variant: the screen pick).
- **Fewer or more layers:** `SH4DER_HEXHEAT_LAYERS` from 1 to 4. Each layer adds one sine and cosine pair to each drawn tile.
- **Driving:** `SH4DER_HEXHEAT_DRIVE` sets how much the camera's travel moves the pattern. At 1 the wave stands still in the world, at 0 it does not stream at all.

## Settings

Every macro here has the default value shown in `include/sh4der_hexheat.h`. A macro with an `#ifndef` guard can be set on the compiler's command line. The others are fixed by the header.

| Macro | Default | What it does |
|---|---|---|
| `SH4DER_HEXHEAT_S` | 8.0 | Hexagon size: centre to corner, screen pixels (13.9 wide, 16 high). |
| `SH4DER_HEXHEAT_LAYERS` | 3 | Stacked waves, 1 to 4. With 4 the finest wave is shorter than one tile. |
| `SH4DER_HEXHEAT_WAVE_HEX` | 7.0 | Longest wave along the screen's x, in hexagon widths (6 to 8). |
| `SH4DER_HEXHEAT_WAVE_HEX_UP` | 7.0 | Longest wave up the screen, in hexagon widths. |
| `SH4DER_HEXHEAT_RISE_HEX` | 1.5 | How fast the wave rises, hexagon widths a second (1 to 2). |
| `SH4DER_HEXHEAT_WIND` | 0.35 | Sideways drift as a share of the rise (0.2 to 0.5). |
| `SH4DER_HEXHEAT_LAYER_FRAC` | 0.125 | Thickness of the haze layer, as a share of the screen's height (0.10 to 0.15). |
| `SH4DER_HEXHEAT_D0` | 30.0 | Distance in metres where the haze becomes full. Keep it under about 4 times the near cut. |
| `SH4DER_HEXHEAT_PEAK` | 0.25 | Largest tile move at the sheet's foot, as a share of `S` (a quarter of `S`). |
| `SH4DER_HEXHEAT_LENS` | 0.1 | How much each tile swells and shrinks (0 turns it off). |
| `SH4DER_HEXHEAT_DRIVE` | 0.5 | Share of the camera's travel that streams the pattern. |
| `SH4DER_HEXHEAT_CELLS_MAX` | 200 | Most tiles in one frame. Raise it with a smaller `S`. |
| `SH4DER_HEXHEAT_BAND_W` | 256 | Band width, texels (fixed). |
| `SH4DER_HEXHEAT_BAND_H` | 128 | Band height, texels (fixed). |
| `SH4DER_HEXHEAT_OFFSET_MAX` | 0.32 | Largest move anywhere, as a share of `S`. Fixed: it must stay under one third. |
| `SH4DER_HEXHEAT_NEAR_FADE` | 0.5 | Move grows from 0 at the cut's line to full this far above it, in `S` (fixed). |
| `SH4DER_HEXHEAT_EDGE` | 24.0 | Pixels over which the move grows from 0 at the band's left, right and top (fixed). |
| `SH4DER_HEXHEAT_CUT` | 0.25 | Tiles whose largest move is under this many pixels are not drawn (fixed). |
| `SH4DER_HEXHEAT_FOOT` | `S` + 4 | Rows of the band under the anchor (fixed by `S`). |

The header refuses to compile when the settings cannot work: `OFFSET_MAX` at a third of `S` or more, `PEAK` above `OFFSET_MAX`, or too many tiles for `CELLS_MAX`. Read those messages before you change `S`.

The street demo's values: the sheet stands 70 m ahead (`HEAT_DIST`, in `demo/pl4nar/src/heat.h`), and the band holds what is farther than 64 m (`HEXH_NEAR_BACK` 6 m, in `demo/pl4nar/src/heat_hex.h`).

## Pitfalls

- **Sample the band filtered.** With a point-sampled band a tile's picture jumps by whole pixels and its edges show, like cracked glass. Use bilinear filtering.
- **Things beyond the cut must be in the band.** A tile replaces what is under it. A car or a far shadow that is not in the band vanishes when it moves past the cut.
- **Nothing nearer than the cut shimmers.** The haze can reach from about `D0` metres out, but the band holds only what is past the cut, so nothing nearer moves. A nearer cut would put near things, such as traffic or lamp posts, into the band, and the band would then have to carry them.
- **Tiles along a stripe move together, tiles across do not.** The field is stripes (every layer runs along one line), so the shimmer reads as bands that slide. Neighbouring tiles across a stripe can move differently, and on hard edges in the far picture the tiles' edges show small steps.
- **At one driving speed the pattern stands still.** A car's speed works against the rise. Slower, the stripes climb; faster, they run down; at one speed between the two they stand still and every tile holds its offset. This is how the formulas work, not a fault.
- **A turn speeds the shimmer up.** A turn slides the pattern through the tiles, so each tile's move changes quickly. The header has no fade or hold for a turn.
- **Do not move a tile's home.** The home comes from the two integers alone, and every tile is drawn at home plus its move. Never add the move to last frame's place, and never roll a random number a frame.
- **The band's picture is packed twice.** The band is packed into the render target, then the tile is packed onto the screen. Colours can shift a little, so a tile at rest may look slightly lighter or darker than the picture round it.
- **Keep the tiles beyond the cut.** A tile is drawn at the cut's depth with a depth test, so anything nearer covers it. Keep nearer things out of the band, and keep the tiles over the band's far part.
- **Give the ground plane through the sheet's foot on a hill.** On a climb the eye can be under that plane. No ray lands there, every tile is judged on the sheet, and the haze stays on.
- **The fast exponential.** The envelope uses SH4ZAM's fast `exp`, good to a few per cent. Keep `D0` under about 4 times the near cut (see the settings).
- **The band needs room.** A render target must have a free 256 x 128 region. Where none is free, draw no tiles.

## Related

- [Planar reflection](pl4nar.md): the reflection pass whose target holds the band in the street demo.
- [Screen warp](warp.md): heat as a mesh over a copy of the frame, the other way to bend the picture.
- [Camera and screen](../start-here/genre-camera-and-screen.md), [Budgets](../limits/budgets.md)
- [What do you want?](../start-here/what-do-you-want.md)
- [License and credit](../start-here/license-and-credit.md)
