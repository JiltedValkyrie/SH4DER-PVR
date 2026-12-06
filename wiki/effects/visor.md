---
title: "Visor looks [visor]: night vision, amber and thermal, and how to add one"
tags: [effect, visor, post]
updated: 2026-12-06
sources: [include/sh4der_visor.h, src/sh4der_visor.c, include/sh4der_look.h, include/sh4der_focus.h, README.md "The visor effect", README.md "Visor tuning"]
---
# Visor looks [visor]: night vision, amber and thermal, and how to add one

**What you will learn:** how to make the whole picture look as if it is seen through goggles or a scope (night vision, amber or thermal), how it fades in and out, and the calls a program makes, in the order it makes them.
**For:** a programmer making goggles, a thermal scope, an old monitor or a robot's point of view.

> **In plain words.** The screen looks as if you were seeing it through a device. Night vision turns everything green and adds grain and faint lines. Amber is a warm, single-colour view. Thermal turns brightness into a colour: hot things glow white, cold things go dark blue. Each look is described by a small set of numbers, so a new look is mostly a matter of picking new numbers. The look fades in and out over a fraction of a second.

## Try this first

1. Start from NIGHT. `sh4der_visor_preset(SH4DER_VISOR_NIGHT, &vd)` copies its row out of the header's table. The row sets grain 0.25, bloom 0.35, vignette 0.45 and scanline 0.15. It also sets gain (0.30, 1.00, 0.35), lift (0.00, 0.05, 0.00), contrast 1.20 and exposure 1.10. Gain scales a colour channel and lift shifts it. The three numbers in each bracket are for red, green and blue, in that order.
2. Fade: `sh4der_visor_fade(&vf, on, dt)` fades the look in over `SH4DER_VISOR_FADE_IN_S` (0.25 s) and out over `SH4DER_VISOR_FADE_OUT_S` (0.40 s).
3. Grain: the grain is a tile of `SH4DER_VISOR_GRAIN_TEX` 32 pixels. Each frame it moves by `SH4DER_VISOR_GRAIN_SPEED_U` 0.37 tile widths across, and by `SH4DER_VISOR_GRAIN_SPEED_V` 0.61 tile widths down.
4. Vignette: the clear middle is a disc `SH4DER_VISOR_VIG_R` 280.0 pixels in radius. The darkening falls off softly over `SH4DER_VISOR_VIG_FEATHER` 200.0 pixels.

Header: [include/sh4der_visor.h](../../include/sh4der_visor.h). Source: [src/sh4der_visor.c](../../src/sh4der_visor.c). Guide: [Genre guide: camera and screen](../start-here/genre-camera-and-screen.md), entry "Screen filters [visor]".

## What it does

A look is one description (`sh4der_visor_desc_t`) with five parts:

- **Grade**: gain and lift for each colour channel (red, green and blue), and one contrast and one exposure for the whole picture. Together they set the colour of the look. `sh4der_visor_grade` moves the grade away from neutral by the fade amount. `sh4der_look_solve` turns the grade into layers, which are drawn over the picture.
- **Grain**: a tile of noise that multiplies the picture. It moves each frame, so it looks as if it crawls.
- **Bloom**: an amount only. The visor does not draw bloom (the soft glow round bright things). Your bloom pass reads the number.
- **Vignette**: a dark area at the edge of the screen, with a soft, feathered edge.
- **Scanlines**: a tile of dark rows, like the lines on an old television, that multiplies the picture.

Thermal works differently. A grade works on each colour channel separately, so it cannot turn brightness into a colour ramp (a set of colours that brightness moves through). THERMAL therefore draws a map instead. The frame read of [Exposure and grade [look]](look.md) (the 80 x 60 grid that the screen is read into) goes through a 64-entry brightness table into a 128 x 64 texture. That texture is drawn over the whole screen, with the fade as its alpha (how see-through it is). The map is last frame's picture, on a coarse grid.

NIGHT, AMBER and THERMAL are rows of one table in the header. `sh4der_visor_preset` copies one row out. `sh4der_visor_fade` returns a smooth value from 0 to 1, which eases toward on or off over the fade times.

## When to use it

- **Night vision, amber or thermal** for goggles, a scope, a security monitor, or a robot's view.
- **Not for a plain colour grade.** For a grade with no device in the story, use [Exposure and grade [look]](look.md) directly.
- **Thermal uses brightness only.** The map takes the picture's brightness from the look's frame read. The grade is not used for thermal.

## How to add it

What you need first: the look effect's frame read, which gives the 80 x 60 grid (see [Exposure and grade [look]](look.md)), and a 640 x 480 screen. The overlays are sized for 640 x 480.

### At load

1. `sh4der_visor_init(&vg)` returns 0, or -1 when video memory is short. It makes the thermal map's texture, the grain and scanline textures, and four layer headers. A layer header is the settings block that the PVR (the Dreamcast's graphics chip, see the [glossary](../glossary.md)) reads for one kind of drawing, sent before its vertices. The layer, grain, scanline and vignette headers are all translucent (see-through).
2. `sh4der_visor_preset(SH4DER_VISOR_NIGHT, &vd)` copies the row for the mode into `vd`. For thermal, it also fits the grade to the thermal ramp (its three colour stops are listed below). `SH4DER_VISOR_OFF` is not a preset, and returns -1.
3. Make the two tiles, the grain and the scanlines, and load each one into video memory. `sh4der_visor_noise_grid(grain, vd.grain)` fills the grain tile's 32 x 32 `uint16_t` values, and `pvr_txr_load(grain, vg.grain_tex, SH4DER_VISOR_GRAIN_BYTES)` loads it. `sh4der_visor_scan_grid(scan, vd.scanline)` fills the scanline tile's 8 x 8 values, and `pvr_txr_load(scan, vg.scan_tex, SH4DER_VISOR_SCAN_BYTES)` loads them. The strength is built into each tile's values, not added at draw time. So when a tile's amount changes, build and load that tile again.
4. `sh4der_visor_lut(lut)` fills the 64-entry brightness table that thermal uses.

### Each frame

1. `amount = sh4der_visor_fade(&vf, on, dt)` gives how far the visor is up, from 0 to 1. Pass `on` as 1 to bring the visor up, and 0 to take it down. When `amount` is 0, draw none of the visor.
2. For night and amber, `sh4der_visor_grade(&vd, amount, &gr)` builds the grade. Then `n = sh4der_look_solve(&gr, layers)` turns it into `n` layers.
3. For thermal, `sh4der_visor_thermal_grid(lut, grid, texels)` turns the 80 x 60 grid into the map's texels (the pixels of the texture). Then `sh4der_focus_upload(&vg.thermal, texels)` uploads them.
4. In the translucent list (the list of see-through polygons, which the PVR blends with what is already drawn behind them), after the world is drawn, draw the look. For night and amber, use `sh4der_visor_draw_grade(&vg, layers, n)`. For thermal, use `sh4der_visor_draw_thermal(&vg, amount)`. Then draw the grain, the scanlines and the vignette with `sh4der_visor_draw_grain(&vg, frame)`, `sh4der_visor_draw_scanline(&vg)` and `sh4der_visor_draw_vignette(&vg, vd.vignette, amount)`.

### Code sketch

```c
#include <kos.h>
#include "sh4der_visor.h"

static sh4der_visor_gpu_t vg;
static sh4der_visor_desc_t vd;
static sh4der_visor_fade_t vf;                          /* the fade starts at 0, so the visor is off */
static uint16_t lut[SH4DER_VISOR_LUT_BINS];
static uint16_t grain[SH4DER_VISOR_GRAIN_TEX * SH4DER_VISOR_GRAIN_TEX];
static uint16_t scan[SH4DER_VISOR_SCAN_TEX * SH4DER_VISOR_SCAN_TEX];
static uint16_t texels[SH4DER_FOCUS_TEX_W * SH4DER_FOCUS_TEX_H];

int visor_setup(int mode) {                              /* after pvr_init */
    if (sh4der_visor_init(&vg) != 0) return -1;          /* no video memory */
    if (sh4der_visor_preset(mode, &vd) != 0) return -1;
    sh4der_visor_noise_grid(grain, vd.grain);
    pvr_txr_load(grain, vg.grain_tex, SH4DER_VISOR_GRAIN_BYTES);
    sh4der_visor_scan_grid(scan, vd.scanline);
    pvr_txr_load(scan, vg.scan_tex, SH4DER_VISOR_SCAN_BYTES);
    sh4der_visor_lut(lut);
    return 0;
}

/* Call inside the translucent list, after the world. grid: the look's 80 x 60 RGB565 frame read. */
void visor_draw(int on, float dt, const uint16_t *grid, unsigned frame) {
    sh4der_look_grade_t gr;
    sh4der_look_layer_t layers[SH4DER_LOOK_LAYERS];
    const float amount = sh4der_visor_fade(&vf, on, dt);
    int n = 0;

    if (amount <= 0.0f) return;                          /* off: draw nothing */
    if (vd.thermal) {
        sh4der_visor_thermal_grid(lut, grid, texels);
        sh4der_focus_upload(&vg.thermal, texels);
        sh4der_visor_draw_thermal(&vg, amount);
    } else {
        sh4der_visor_grade(&vd, amount, &gr);
        n = sh4der_look_solve(&gr, layers);
        sh4der_visor_draw_grade(&vg, layers, n);
    }
    sh4der_visor_draw_grain(&vg, frame);
    sh4der_visor_draw_scanline(&vg);
    sh4der_visor_draw_vignette(&vg, vd.vignette, amount);
}
```

## Settings that matter

The values come from the README's "Visor tuning" table and the header's `#define` lines.

| Macro | Default | What it does |
| --- | --- | --- |
| `SH4DER_VISOR_FADE_IN_S` | 0.25 | Seconds to fade from off to on |
| `SH4DER_VISOR_FADE_OUT_S` | 0.40 | Seconds to fade from on to off |
| `SH4DER_VISOR_GRAIN_TEX` | 32 | Side of the grain tile, in pixels (a power of 2) |
| `SH4DER_VISOR_GRAIN_SPEED_U` | 0.37 | How far the grain moves each frame across, in tile widths |
| `SH4DER_VISOR_GRAIN_SPEED_V` | 0.61 | How far the grain moves each frame down, in tile widths |
| `SH4DER_VISOR_SCAN_TEX` | 8 | Side of the scanline tile, in texels (a power of 2) |
| `SH4DER_VISOR_SCAN_PX` | 2 | Screen pixels given to each row of the scanline tile |
| `SH4DER_VISOR_VIG_R` | 280.0 | Radius of the vignette's clear disc, in pixels |
| `SH4DER_VISOR_VIG_FEATHER` | 200.0 | Falloff of the vignette, in pixels |
| `SH4DER_VISOR_Z` | 1.0 | Depth of the overlays: the PVR's depth number for them (a larger number is nearer the camera, see the [glossary](../glossary.md)). Your program sets the list's sort order. |

The three shipped looks, from the header's preset table. In the Grade column, the three numbers of gain and lift are for red, green and blue, in that order.

| Mode | Grain | Bloom | Vignette | Scanline | Grade |
| --- | --- | --- | --- | --- | --- |
| NIGHT | 0.25 | 0.35 | 0.45 | 0.15 | gain (0.30, 1.00, 0.35), lift (0.00, 0.05, 0.00), contrast 1.20, exposure 1.10 |
| AMBER | 0.20 | 0.20 | 0.40 | 0.25 | gain (1.00, 0.62, 0.10), lift (0.02, 0.01, 0.00), contrast 1.10, exposure 0.95 |
| THERMAL | 0.10 | 0.25 | 0.30 | 0.00 | fitted from the thermal ramp |

The thermal colour ramp has three colour stops, which are in the header: cold (0.02, 0.02, 0.20), middle (0.95, 0.25, 0.05) and hot (1.00, 0.95, 0.80).

## Pitfalls

- **A fade of 0 draws nothing.** Check the amount first, and skip the draws.
- **Thermal skips the grade.** When `vd.thermal` is set, the map replaces the grade. Do not draw the grade layers for it.
- **Tiles hold their strength.** The grain and scanline amounts are in the tile values, not in the draw calls. After you change `vd.grain` or `vd.scanline`, build the tile again and load it.
- **Bloom is a number here.** Your bloom pass reads `vd.bloom`.
- **The thermal map is last frame's picture, on a coarse grid.** Expect a soft, blocky thermal look.
- **The overlays are sized for 640 x 480.** The quads and the vignette take their size from the screen size that [Fake focus blur [focus]](focus.md), the effect that lays a blurred copy of the picture over the sharp one, is built for: 640 x 480 pixels (`SH4DER_FOCUS_SCREEN_W` and `SH4DER_FOCUS_SCREEN_H`). A 320 x 240 screen needs its own sizes.
- **Draw in the translucent list, after the world.** That list holds the see-through polygons, which the PVR blends with what is already drawn behind them. The overlay headers are translucent, so they belong there.
- **Set-up order.** Call `sh4der_visor_preset` before the grain and scanline tiles, because the tiles are built from `vd`. The tiles and the brightness table (the LUT) start blank, so your program must fill and load them.
- **Video memory.** The visor needs about 16 KB for the thermal map, 2 KB for the grain tile and 128 bytes for the scanline tile. The thermal texels you pass in take 16 KB of RAM.
- **Init can fail.** `sh4der_visor_init` returns -1 when video memory is short. Then draw none of the visor.
- **No free call.** The header has no call that gives the visor's video memory back. Call `sh4der_visor_init` once, not every frame.

## Related

- [Exposure and grade [look]](look.md): the grade and the frame read that the visor uses.
- [Fake focus blur [focus]](focus.md): the thermal texture and the vignette mesh come from the focus effect.
- [Screen overlays [lens]](lens.md): a vignette, grain and flash without a device look.
- [Old film wear [film]](film.md): flicker, scratches and dust for an old-film look, a different wear on the same picture.
- [Genre guide: camera and screen](../start-here/genre-camera-and-screen.md), [What do you want to make?](../start-here/what-do-you-want.md).
