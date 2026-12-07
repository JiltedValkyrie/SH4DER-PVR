---
title: "Heat haze hexagons [hexheat]: a honeycomb of small hexagons that shimmers over a hot far view"
tags: [effect, hexheat, heat-haze, render-target, screen-to-world]
updated: 2026-12-06
sources: [include/sh4der_hexheat.h, test/hexheat_test.c, README.md "The hexheat effect", demo/pl4nar/src/heat_hex.h, demo/pl4nar/src/demo.c, demo/pl4nar/host/heat_hex_test.c]
---
# Heat haze hexagons [hexheat]: a honeycomb of small hexagons that shimmers over a hot far view

![Heat haze shimmering over the road ahead of a car](../images/hexheat.gif)

**What you will learn:** how to make heat shimmer over a far view with a honeycomb of small hexagons. The hexagons stay in place and move only a little. You will also learn where the far picture under them comes from, and how to place the honeycomb in the world.

**For:** a programmer who wants heat shimmer over a hot far view (a road, a runway, a desert horizon) on the PVR, which is the Dreamcast's graphics chip, without copying the screen.

> **In plain words.** Hot air over a far road makes the far picture wobble. Here the far part of the picture is cut into a honeycomb of small six-sided tiles. Each tile keeps its own place and is only nudged a little: by about a quarter of its size, and never by a third. A slow, smooth wave runs up through the honeycomb and drifts sideways. Tiles on the same stripe of the wave move together. No tile leaves its place, and nothing is rolled at random. Each tile is judged at the spot in the world that it shows, so the haze is strongest low down and far away.

## Words used on this page

- **Far picture:** the part of the world that lies beyond the near cut. The tiles only ever show this part.
- **Near cut:** a distance in metres from the camera. Everything nearer than it is left out of the far picture. So nothing nearer than the cut shimmers.
- **Band:** a strip of 256 x 128 pixels inside a render target. A render target is a picture your program draws into, off the screen. The band holds the far picture, and each tile takes its picture from the band.
- **Sheet:** an imaginary upright wall, a set distance in front of the camera, where the haze stands.
- **Home:** the fixed place where a tile sits on the honeycomb. It is worked out from two whole numbers, called q and r, that name the tile's spot in the grid. A tile never leaves its home.
- **Offset:** how far a tile is nudged away from its home in a given frame. A tile is drawn at its home plus its offset.
- **Wave and layer:** the shimmer is made of waves. Each layer is one wave, and the layers are added together. Every layer runs along one line, so the shimmer forms stripes across the honeycomb.
- **Rise:** the speed at which the waves climb up the screen.
- **Translucent list:** the group of see-through shapes the PVR draws after the solid things.
- **Street demo:** a sample program in this project (its folder is `demo/pl4nar`). It is a car driving on a street, and it shows this effect in use.
- **SH4ZAM:** a separate maths library for the Dreamcast's processor. This library uses it for square roots, sines, cosines and similar sums. It is a separate project, and this library only calls it.

## What it looks like

You see the far part of the picture, the road, the far houses and the sky, through a honeycomb of six-sided tiles. Each tile shows the part of the picture that is under it, and it slides a little. Along a stripe the tiles move together, and across the stripes they move differently. The shimmer is strongest near the bottom of the far view, and it fades out as the view rises toward the sky. Nothing nearer than the near cut shimmers.

## How to add it

The library does the maths and gives you the vertices. Your program draws the far world into the band, and then draws the tiles over the screen.

**At load:**

1. Include `sh4der_hexheat.h`. Keep one `sh4der_hexheat_t` for the whole run, and zero it with `sh4der_hexheat_reset(&x);`. Also keep one `sh4der_hexheat_view_t` (the frame's camera) and an array of `SH4DER_HEXHEAT_CELLS_MAX * 6` vertices of type `sh4der_hexheat_vtx_t`.

**Each frame, the camera and the ground:**

2. Set up the camera with `sh4der_hexheat_view_look(&view, eye, target, up, fov, screen_w, screen_h);`. The `fov` value is the vertical field of view in radians. The call returns 0 when the camera has no direction. Then describe the ground with `sh4der_hexheat_view_ground(&view, n, d, sheet, near_cut);`. Here `n` is the ground's unit normal (the direction that points up), and `d` is the plane's offset, so that dot(n, p) = d. `sheet` is the distance in metres ahead where the haze stands, and `near_cut` is the distance in metres of the near cut. The rule `0 < near_cut < sheet` must hold. If either call returns 0, draw no tiles this frame.

3. From the second frame on, carry the camera's turn and travel into the scroll with `sh4der_hexheat_follow(&x, &view, g_before, eye_before);`. Here `g_before` and `eye_before` are the previous frame's `view.g` and `view.eye`. Copy them at the end of each frame. Skip this step on the first frame. A turn slides the pattern along with the far picture, and driving forward streams the pattern toward the camera.

**Each frame, the band:**

4. Find where the foot of the sheet lands on the screen. The foot is the point on the ground at the sheet's distance, in the middle of the view. Turn it into a screen position with `sh4der_hexheat_world_to_screen(&view, p, &sx, &sy);`. The street demo projects that point with its own projection rows (see `hex_prepare` in `demo/pl4nar/src/demo.c`). Then call `sh4der_hexheat_band(sx, sy, &x0, &y0);`. It gives the top left corner of the band on the screen, in whole pixels. It returns 0 only when the point is not a number, or lies far outside the screen (beyond -4096 to 8192 pixels). `sh4der_hexheat_mesh` returns 0 and draws nothing when the band's part of the screen is narrower than one hexagon, or shorter than two hexagon radii.

5. Draw the far world into the band. The band is a 256 x 128 region of a render target that you already fill (`SH4DER_HEXHEAT_BAND_W` by `SH4DER_HEXHEAT_BAND_H` texels, with one texel to each screen pixel). Draw it in a pass your program already runs, using the screen's camera and the same projection. Cut away everything nearer than `near_cut`. Include everything the screen shows beyond the cut, translucent things too (a far shadow, smoke, a light's glow). Each tile replaces what is under it with the band, so anything missing from the band disappears when a tile covers it.

**Each frame, the tiles:**

6. Build the tiles with `unsigned n = sh4der_hexheat_mesh(&x, &view, seconds, gate, x0, y0, verts, SH4DER_HEXHEAT_CELLS_MAX, &peak);`. Here `seconds` is the time since the start of the run. `gate` is a number from 0 to 1: 0 turns the heat off, and 1 is full strength. `peak` may be NULL. The call returns how many tiles it wrote. Each tile is 6 vertices, in strip order: the triangles are (0, 1, 2), (1, 2, 3), (2, 3, 4) and (3, 4, 5).

7. Each vertex has two pairs of values. `x, y` is the screen position, where the tile is drawn now. `u, v` is the position in pixels from the band's top left corner, where the tile's picture is. To turn `u, v` into a texture coordinate, add the band's place in the render target, then divide by the target's size.

8. Draw the strips on the translucent list, after the world's solid things have been drawn. The street demo draws them last, after the rest of the world. Use no blending, bilinear filtering, and a depth test at the depth of the near cut, with no depth writes. Turn culling off. The street demo uses its own heat material for this (`hex_draw` in `demo/pl4nar/src/demo.c`).

**Variant: the screen pick.** The same ray-to-ground step is useful on its own. `sh4der_hexheat_screen_to_ground(&view, sx, sy, p, &dist)` gives the world point under a screen point, the way a strategy game finds what the mouse is over. It returns 0 when the ray never lands. `sh4der_hexheat_screen_to_haze(&view, sx, sy, &hit)` gives the point the haze uses for a tile. That is the ground point when the ray lands before the sheet. Otherwise it is the point where the ray crosses the sheet. `hit.h` is the height above the ground at that point.

## Variants

- **The screen pick:** the ray-to-ground step for a mouse pick or a haze point. It is described at the end of the steps above.
- **More or fewer layers:** `SH4DER_HEXHEAT_LAYERS` sets how many waves are stacked, from 1 to 4. Each layer adds one sine and one cosine to each tile drawn.
- **Driving:** `SH4DER_HEXHEAT_DRIVE` sets how much the camera's travel moves the pattern. At 1 the wave stands still in the world. At 0 it does not stream at all.

## Settings

Every macro here has the default value shown in `include/sh4der_hexheat.h`. A macro with an `#ifndef` guard can be set on the compiler's command line. The others are fixed by the header.

| Macro | Default | What it does |
|---|---|---|
| `SH4DER_HEXHEAT_S` | 8.0 | Hexagon size: the distance from the centre to a corner, in screen pixels. The hexagon is 13.9 wide and 16 high. |
| `SH4DER_HEXHEAT_LAYERS` | 3 | How many waves are stacked, from 1 to 4. With 4 the finest wave is shorter than one tile. |
| `SH4DER_HEXHEAT_WAVE_HEX` | 7.0 | Longest wave across the screen, from side to side, in hexagon widths (6 to 8). |
| `SH4DER_HEXHEAT_WAVE_HEX_UP` | 7.0 | Longest wave going up the screen, in hexagon widths. |
| `SH4DER_HEXHEAT_RISE_HEX` | 1.5 | How fast the waves rise, in hexagon widths per second (1 to 2). |
| `SH4DER_HEXHEAT_WIND` | 0.35 | How far the waves drift sideways, as a share of how fast they rise (0.2 to 0.5). |
| `SH4DER_HEXHEAT_LAYER_FRAC` | 0.125 | Thickness of the haze layer, as a share of the screen's height (0.10 to 0.15). |
| `SH4DER_HEXHEAT_D0` | 30.0 | Distance in metres where the haze becomes full. Keep it under about 4 times the near cut. |
| `SH4DER_HEXHEAT_PEAK` | 0.25 | Largest move of a tile at the sheet's foot, as a share of `S` (a quarter of `S`). |
| `SH4DER_HEXHEAT_LENS` | 0.1 | How much each tile swells and shrinks. 0 turns this off. |
| `SH4DER_HEXHEAT_DRIVE` | 0.5 | Share of the camera's travel that streams the pattern. |
| `SH4DER_HEXHEAT_CELLS_MAX` | 200 | Most tiles drawn in one frame. Raise it when you make `S` smaller. |
| `SH4DER_HEXHEAT_BAND_W` | 256 | Band width in texels (fixed). |
| `SH4DER_HEXHEAT_BAND_H` | 128 | Band height in texels (fixed). |
| `SH4DER_HEXHEAT_OFFSET_MAX` | 0.32 | Largest move anywhere, as a share of `S`. Fixed: it must stay under one third. |
| `SH4DER_HEXHEAT_NEAR_FADE` | 0.5 | The move grows from 0 at the height on the sheet where the near cut lies, up to full strength this far above it, in `S` (fixed). |
| `SH4DER_HEXHEAT_EDGE` | 24.0 | Pixels over which the move grows from 0 at the band's left, right and top edges (fixed). |
| `SH4DER_HEXHEAT_CUT` | 0.25 | Tiles whose largest move is under this many pixels are not drawn (fixed). |
| `SH4DER_HEXHEAT_FOOT` | `S` + 4 | Rows of the band below the sheet's foot (fixed by `S`). |

The header refuses to compile when the settings cannot work: `OFFSET_MAX` at a third of `S` or more, `PEAK` above `OFFSET_MAX`, or too many tiles for `CELLS_MAX`. Read those messages before you change `S`.

The street demo puts the sheet 70 m ahead (`HEAT_DIST`, in `demo/pl4nar/src/heat.h`). Its band holds what is farther than 64 m (`HEXH_NEAR_BACK` 6 m, in `demo/pl4nar/src/heat_hex.h`).

## Pitfalls

- **Sample the band filtered.** With a point-sampled band, a tile's picture jumps by whole pixels and its edges show, like cracked glass. Use bilinear filtering.
- **Put everything beyond the cut into the band.** A tile replaces what is under it. A car or a far shadow that is not in the band vanishes when it moves past the cut.
- **Nothing nearer than the cut shimmers.** The haze can reach from about `D0` metres out, but the band holds only what lies past the cut, so nothing nearer moves. A nearer cut would put near things, such as traffic or lamp posts, into the band, and the band would then have to carry them.
- **Tiles along a stripe move together, and tiles across a stripe do not.** The field is made of stripes, because every layer runs along one line. So the shimmer reads as bands that slide. Neighbouring tiles across a stripe can move differently. On hard edges in the far picture, the tiles' edges can show small steps.
- **At one driving speed the pattern stands still.** The waves rise up the screen at their own speed. Driving forward streams the pattern toward the camera, and that stream works against the rise. At the one driving speed where the stream cancels the rise, the stripes stand still and every tile holds its offset. Slower than that, the stripes climb. Faster, they run down. This is how the formulas work, not a fault.
- **A turn speeds the shimmer up.** A turn slides the pattern through the tiles, so each tile's move changes quickly. The library does not fade or hold the shimmer on its own in a turn. The client can fade it: `gate` scales every offset, so a lower gate fades the shimmer on any frame, a turn included. Nothing holds it still.
- **Never move a tile's home.** A tile's home comes from its two whole numbers alone, and every tile is drawn at its home plus its offset. Never add the offset to last frame's place, and never roll a random number each frame.
- **The band's picture is packed twice.** The band is packed into the render target, and then each tile is packed onto the screen. Colours can shift a little, so a tile at rest may look slightly lighter or darker than the picture around it.
- **Keep the tiles beyond the cut.** A tile is drawn at the depth of the near cut, with a depth test, so anything nearer covers it. Keep nearer things out of the band, and keep the tiles over the band's far part.
- **On a hill, give the ground plane through the sheet's foot.** On a climb the eye can be under that plane. No ray lands there, every tile is judged on the sheet instead, and the haze stays on.
- **The fast exponential.** The envelope (how strong the haze is at each height and distance) uses SH4ZAM's fast exponential function (`shz_expf`, called through `sh4der_exp_`), which is good to a few per cent. Keep `D0` under about 4 times the near cut (see the settings).
- **The band needs room.** A render target must have a free 256 x 128 region. Where none is free, draw no tiles.

## Related

- [Planar reflection](pl4nar.md): the reflection pass whose target holds the band in the street demo.
- [Screen warp](warp.md): heat as a mesh over a copy of the frame, the other way to bend the picture.
- [Camera and screen](../start-here/genre-camera-and-screen.md), [Budgets](../limits/budgets.md)
- [What do you want?](../start-here/what-do-you-want.md)
- [License and credit](../start-here/license-and-credit.md)
