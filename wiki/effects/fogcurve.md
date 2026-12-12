---
title: "Fog Table Curves: Haze by Any Curve, Light Shafts That Fade, and a Vertex-Fog Flash"
tags: [effect, fogcurve, fog, fog-table, fog-mode-2, vertex-fog, haze, light-shaft, flash, routine]
updated: 2026-12-07
sources: [include/sh4der_fogcurve.h, test/fogcurve_test.c, demo/pvrhacks/ph_fog.h, demo/pvrhacks/ph_s8.c, wiki/reference.md "The fogcurve effect", wiki/research/pvr-fixed-function-hacks.md]
---
# Fog Table Curves: Haze by Any Curve, Light Shafts That Fade, and a Vertex-Fog Flash

![Paper darts flying through sunlit shafts in an orange canyon, the shafts fading with distance](../images/fogcurve.png)

**What you will learn:** how to fill the PVR's fog table with your own curve of distance; how fog mode 2 turns that curve into the alpha of a see-through polygon, for haze sheets and light shafts that fade by their own distance; how per-vertex fog gives a model a flash toward a second colour; the calls in order; and what goes wrong when a step is off.
**For:** a programmer who wants haze, mist in layers, sunbeams through a window or a canyon rim, a warp tunnel of rings, or a model that flashes white when hit, all for no work per pixel on the SH-4.

> **In plain words.** The PVR can fog every pixel by a table of 128 values, looked up by how far away the pixel is. The table can hold any curve you like: a smooth rise, steps, or rings. Fog mode 2 is a second use of the same table: instead of mixing a polygon's colour toward the fog colour, it paints the polygon in the fog colour with the table's value as its alpha. A see-through box drawn that way glows more the farther away it is, and vanishes right in front of the camera, so a sunbeam can be flown through with no glare. Per-vertex fog is a third use: each vertex says how much to fade toward a second fog colour, which is a free flash. In the FOG SHAFT scene of the PVR hacks disc, a camera flies down a hazy canyon through shafts of sun, and paper darts flash white as they fly into them.

## Try this first

These are the header's defaults (README "Fogcurve tuning"):

| Setting | Value |
|---|---|
| Curve | `SH4DER_FOGCURVE_SMOOTH`: 0 up to `SH4DER_FOGCURVE_NEAR` (2 m), a smooth rise to `SH4DER_FOGCURVE_PEAK` (0.85) at `SH4DER_FOGCURVE_THICK` (48 m) |
| Far depth | `SH4DER_FOGCURVE_FAR`: 128 m, the distance of the table's first entry |
| Flash | `SH4DER_FOGCURVE_FLASH_S`: 0.12 s, at most one per `SH4DER_FOGCURVE_FLASH_GAP` (0.34 s) per model |

1. At load, build the table and load it while the PVR is idle: `sh4der_fogcurve_init(&c, SH4DER_FOGCURVE_SMOOTH)`, `sh4der_fogcurve_table(&c, SH4DER_FOGCURVE_FAR, tbl)`, `sh4der_fogcurve_load(tbl, SH4DER_FOGCURVE_FAR, 0xf29c66)`.
2. Give your world's headers table fog (`cxt.gen.fog_type = PVR_FOG_TABLE`). Everything now fades into the haze colour with distance.
3. Compile `sh4der_fogcurve_sheet_hdr(&shaft, 1, PVR_DEPTHCMP_GEQUAL)` and draw a long box along the sun's direction in the translucent list under it: a sunbeam.

Header: [sh4der_fogcurve.h](../../include/sh4der_fogcurve.h). The test program is `test/fogcurve_test.c`, run by `make test`. The client is the FOG SHAFT scene of the PVR hacks disc (`demo/pvrhacks/ph_s8.c`, the scene and the check's expected result in `ph_fog.h`). Guide: [Genre guide: light and glow](../start-here/genre-light-and-glow.md).

## What it does

### The fog table

For each pixel the PVR takes the pixel's own 1/w (one over its distance from the eye), multiplies it by the far depth register, and holds the result between 1 and 255.99. The table has 128 entries. Entry k stands for a scaled 1/w of 2^(k / 16) x (1 + (k % 16) / 16):

| Entry | Distance, with the far depth 128 m |
|---|---|
| 0 | 128 m, and everything beyond it |
| 16 | 64 m |
| 32 | 32 m |
| 64 | 8 m |
| 112 | 1 m |

So there are 16 entries for each halving of the distance: the table is fine near the eye and coarse far away. Each table word holds two bytes, an entry's value and the next one's, and the chip draws a straight line between them. `sh4der_fogcurve_depth(k, far)` gives the distance of entry k, and `sh4der_fogcurve_at(tbl, far, invw)` what the chip gives a pixel. That read is two steps you can also call apart: `sh4der_fogcurve_entry(far, invw)` is the pixel's place in the table, in entries (the whole part the entry, the rest the share of the way to the next), and `sh4der_fogcurve_at_entry(tbl, pos)` the value at a place. A check of a read-back uses them to allow a share of an entry either side.

### The curves

| Curve | What the table holds | What you see |
|---|---|---|
| `SH4DER_FOGCURVE_SMOOTH` | 0 up to `near`, a smooth rise to `peak` at `thick` | Soft haze that thickens toward the horizon |
| `SH4DER_FOGCURVE_LAYERS` | The same rise in `steps` flat steps | Haze in layers with sharp edges; a sunbeam cut into slices |
| `SH4DER_FOGCURVE_RINGS` | The smooth rise cut into bands `ring` entries apart, moved by `shift` | Rings of haze; raise `shift` a little every frame and they rush toward the camera |

### Three ways to use one table

| Fog type in the header | What happens to each pixel | Use |
|---|---|---|
| `PVR_FOG_TABLE` | Its colour is blended toward the table fog colour by the table's value | Ordinary distance haze on the world |
| `PVR_FOG_TABLE2` (mode 2) | Its colour becomes the table fog colour and its alpha the table's value | Haze sheets and light shafts that fade by their own distance |
| `PVR_FOG_VERTEX` | Its colour is blended toward the vertex fog colour by the offset colour's alpha, set in each vertex | A hit flash, a heat glow, a tint by height |

A polygon has one fog type. The vertex fog colour is a second register (`sh4der_fogcurve_vertex_rgb`), so a frame can have haze in one colour and flashes in another.

## When to use it

- Haze or dust in a canyon, a desert, a factory hall: the world in table fog.
- Mist that lies in layers over a floor: flat sheets in mode 2 at a few heights, perhaps with the layered curve.
- Sunbeams through a window, a forest roof or a canyon rim, that the camera can fly through.
- A warp tunnel or a speed effect: the ring curve with its shift moved each frame.
- A model that flashes white when it is hit, glows red with heat, or turns pale with height.
- Not for a fade that depends on anything but distance from the eye: the table only sees 1/w.

## How to add it

What you need: one table for the whole frame, the headers for each way you use it, and, for a flashing model, a texture (a small white one will do).

### At load

1. A curve: `sh4der_fogcurve_init(&c, kind)`, then change `near`, `thick`, `peak`, `steps` or `ring` if you want.
2. The far depth as the register will hold it: `far = sh4der_fogcurve_far_held(128.0f)`.
3. The table: `sh4der_fogcurve_table(&c, far, tbl)`.
4. With the PVR idle: `sh4der_fogcurve_load(tbl, far, haze_rgb)` and `sh4der_fogcurve_vertex_rgb(flash_rgb)`.
5. Headers: your world's with `cxt.gen.fog_type = PVR_FOG_TABLE`; `sh4der_fogcurve_sheet_hdr(&sheet, 0, PVR_DEPTHCMP_GEQUAL)` for a blended haze sheet; `sh4der_fogcurve_sheet_hdr(&beam, 1, PVR_DEPTHCMP_GEQUAL)` for an added light shaft; a textured context with MODULATE through `sh4der_fogcurve_flash_cxt(&cxt)` for each model that flashes.

### Each frame

6. If the curve changed (a ring curve's shift, a new far depth): wait for the PVR to be idle, then `sh4der_fogcurve_table` and `sh4der_fogcurve_load` again.
7. The world in the opaque list under its table-fog headers.
8. Each flashing model: each vertex's offset colour is `sh4der_fogcurve_oargb(sh4der_fogcurve_flash(age - delay, SH4DER_FOGCURVE_FLASH_S))`, where `age` is the time since its flash began and `delay` a little more for the vertices farther from where it was hit, so the flash runs across the model. Start a flash only when `sh4der_fogcurve_flash_ok(since)`.
9. The haze sheets and the light shafts in the translucent list under the mode 2 headers. Their vertex colour and alpha do not count. For a box-shaped shaft, send only the sides that face the camera, so the light is added once and not twice.

### Code sketch

```c
#include "sh4der_fogcurve.h"
#include "sh4der_pvrx.h"

static pvr_poly_hdr_t hdr_beam;
static float tbl[SH4DER_FOGCURVE_TABLE], far;

void haze_load(void) {
    sh4der_fogcurve_t c;

    sh4der_fogcurve_init(&c, SH4DER_FOGCURVE_SMOOTH);
    far = sh4der_fogcurve_far_held(SH4DER_FOGCURVE_FAR);
    sh4der_fogcurve_table(&c, far, tbl);
    sh4der_pvrx_wait_idle();                         /* the fog registers only change while the chip draws nothing */
    sh4der_fogcurve_load(tbl, far, 0xf29c66u);
    sh4der_fogcurve_vertex_rgb(0xffffffu);
    sh4der_fogcurve_sheet_hdr(&hdr_beam, 1, PVR_DEPTHCMP_GEQUAL);
}

/* a dart's vertex: since is the time since its flash began, delay a little more toward its tail */
uint32_t dart_offset(float since, float delay) {
    return sh4der_fogcurve_oargb(sh4der_fogcurve_flash(since - delay, SH4DER_FOGCURVE_FLASH_S));
}
```

## Settings

| Name | Value | What it does |
|---|---|---|
| `SH4DER_FOGCURVE_FAR` | `128.0f` | The far depth in metres: entry 0, and everything beyond it |
| `SH4DER_FOGCURVE_NEAR` | `2.0f` | Metres: the curve is 0 up to here |
| `SH4DER_FOGCURVE_THICK` | `48.0f` | Metres: the curve is at its peak from here on |
| `SH4DER_FOGCURVE_PEAK` | `0.85f` | The curve's top, 0 .. 1 |
| `SH4DER_FOGCURVE_STEPS` | `4u` | Steps of the layered curve, above 0 |
| `SH4DER_FOGCURVE_RING` | `8.0f` | Table entries per ring of the ring curve (16 entries are one halving of the distance) |
| `SH4DER_FOGCURVE_RING_LOW` | `0.2f` | The ring curve between its rings, as a share of the smooth curve |
| `SH4DER_FOGCURVE_FLASH_S` | `0.12f` | A hit flash's length in seconds |
| `SH4DER_FOGCURVE_FLASH_HOLD` | `0.4f` | The share of a flash held at full before it fades |
| `SH4DER_FOGCURVE_FLASH_GAP` | `0.34f` | Seconds between the starts of two flashes of one model: under three per second |
| `SH4DER_FOGCURVE_TABLE` | `129u` | Values of KallistiOS's custom fog table (128 entries and the last one's pair) |

## Variants

| Variant | What changes |
|---|---|
| Thicker or thinner haze | Move `near` and `thick`, or the far depth: half the far depth puts every entry at half the distance, so the haze comes twice as close. |
| Haze in layers | `SH4DER_FOGCURVE_LAYERS`: flat steps of haze, and a sunbeam cut into slices by distance. |
| Rings rushing in | `SH4DER_FOGCURVE_RINGS` with `shift` raised a little each frame (the FOG SHAFT scene moves it with the flight speed). The table must be loaded again each time, with the PVR idle. |
| Beam or sheet | One mode 2 header added for light, one blended for haze; both read the same table. |
| Flash colour | `sh4der_fogcurve_vertex_rgb`: white for a hit, red for heat, blue for cold. |
| Tint by height | The same per-vertex fog with the amount from each vertex's height instead of a flash. |

## What each mistake looks like

The FOG SHAFT scene has a key for the curve, the far depth and what the fog does.

| Mistake | What you see |
|---|---|
| A shaft without mode 2, at a fixed alpha | A flat slab of light, as bright near as far; flying into it fills the screen with glare. |
| The world without table fog | The canyon ends in a hard edge against the haze colour instead of fading into it. |
| The table loaded while the chip draws | The render already under way takes part of the new table: the haze jumps for a frame. |
| A custom table loaded after a fog colour with alpha below 1 | KallistiOS scales a custom table by that alpha: all the haze is weaker. `sh4der_fogcurve_load` sets the alpha to 1 first. |
| Every side of a shaft's box sent | The light is added twice where the back sides show through: the beam turns flat white. |
| Per-vertex fog on an untextured model | No flash: the offset colour is only carried by textured vertices. |
| Flashes faster than three per second | A strobe. `sh4der_fogcurve_flash_ok` keeps them apart. |

## Pitfalls

- **One table and one far depth per render.** Every polygon with table fog or mode 2 in a render reads the same table. Two effects that want different curves need different renders.
- **Load only while the chip is idle.** The fog registers must not change while a render reads them: wait for the PVR first, every time.
- **The table is coarse far away.** Each entry covers a sixteenth of a halving of the distance, so between 64 m and 128 m (with the far depth 128) there are only 16 entries. Put the sharp parts of a curve near the eye.
- **Beyond the far depth everything gets entry 0.** Make the far depth at least the far end of your world, or the haze stops changing there.
- **The far depth is held in 7 bits of mantissa.** 128, 96 and 100 are held exactly; `sh4der_fogcurve_far_held` gives the value the register really holds, so build the table with it.
- **A polygon has one fog type.** A flashing model cannot also have table fog; work its haze out on the SH-4 (`sh4der_fogcurve_at_depth`) and put it in its vertex colour, as the FOG SHAFT scene does for its darts.
- **Mode 2 ignores the vertex colour and alpha.** Every mode 2 polygon is the table fog colour. A second colour of beam needs a second render or a different trick.

## Related

- [Mist Bank](mist.md): upright mist slices; mode 2 could fade them by distance.
- [Shadow Shafts](shafts.md): light shafts from the frame's dark shapes, another way to draw beams.
- [Film Negatives](negative.md): the scene before it on the same disc.
- [PVR fixed-function hacks](../research/pvr-fixed-function-hacks.md): the research page this effect comes from (trick 6, scene 8).
- [Genre guide: light and glow](../start-here/genre-light-and-glow.md).
