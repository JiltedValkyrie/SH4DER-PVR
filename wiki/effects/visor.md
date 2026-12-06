---
title: "Visor looks [visor]: night vision, amber and thermal, and how to add one"
tags: [effect, visor, post]
updated: 2026-12-06
sources: [include/sh4der_visor.h, src/sh4der_visor.c, include/sh4der_look.h, include/sh4der_focus.h, README.md "The visor effect", README.md "Visor tuning"]
---
# Visor looks [visor]: night vision, amber and thermal, and how to add one

**What you will learn:** how to make the whole picture look as if it is seen through goggles or a scope (night vision, amber or thermal), how it fades in and out, and the calls a program makes, in order.
**For:** a programmer making goggles, a thermal scope, an old monitor or a robot's point of view.

> **In plain words.** The screen looks as if you were seeing it through a device. Night vision turns everything green and adds grain and faint lines. Amber is a warm, single-colour view. Thermal turns brightness into a colour: hot things glow white, cold things go dark blue. Each look is a small table of numbers, so a new look is mostly new numbers. The look fades in and out over a fraction of a second.

## Try this first

1. Start from NIGHT: `sh4der_visor_preset(SH4DER_VISOR_NIGHT, &d)` copies its row out of the header's table. The row is grain 0.25, bloom 0.35, vignette 0.45 and scanline 0.15, with gain (0.30, 1.00, 0.35), lift (0.00, 0.05, 0.00), contrast 1.20 and exposure 1.10.
2. Fade: `sh4der_visor_fade(&f, on, dt)` takes `SH4DER_VISOR_FADE_IN_S` 0.25 s to fade in and `SH4DER_VISOR_FADE_OUT_S` 0.40 s to fade out.
3. Grain: a tile of `SH4DER_VISOR_GRAIN_TEX` 32 pixels, moved each frame by `SH4DER_VISOR_GRAIN_SPEED_U` 0.37 and `SH4DER_VISOR_GRAIN_SPEED_V` 0.61 tile widths.
4. Vignette: a clear disc of `SH4DER_VISOR_VIG_R` 280.0 pixels, with a falloff of `SH4DER_VISOR_VIG_FEATHER` 200.0 pixels.

Header: [include/sh4der_visor.h](../../include/sh4der_visor.h). Source: [src/sh4der_visor.c](../../src/sh4der_visor.c). Guide: [Genre guide: camera and screen](../start-here/genre-camera-and-screen.md), entry "Screen filters [visor]".

## What it does

A look is one description with five parts (`sh4der_visor_desc_t`):

- **Grade**: a line per colour channel (gain, lift, contrast, exposure) that sets the colour of the look. `sh4der_visor_grade` moves it from neutral by the fade amount. `sh4der_look_solve` turns it into layers that are drawn over the picture.
- **Grain**: a noise tile that multiplies the picture. It moves each frame, so it crawls.
- **Bloom**: an amount only. The visor does not draw bloom. Your bloom pass reads the number.
- **Vignette**: a dark, feathered disc at the edge of the screen.
- **Scanlines**: a tile of dark rows that multiplies the picture.

Thermal works differently. A line per channel cannot turn brightness into a colour ramp, so THERMAL draws a map instead. The look's frame read (an 80 x 60 grid) goes through a 64-entry brightness table into a 128 x 64 texture. That texture is drawn over the whole screen, with the fade as its alpha. The map is last frame's picture, on a coarse grid.

NIGHT, AMBER and THERMAL are rows of one table in the header. `sh4der_visor_preset` copies a row out. `sh4der_visor_fade` returns a smooth 0 to 1 value, which eases toward on or off over the fade times.

## When to use it

- **Night vision, amber or thermal** for goggles, a scope, a security monitor, or a robot's view.
- **Not for a plain colour grade.** For a grade with no device in the story, use [Exposure and grade [look]](look.md) directly.
- **Thermal uses brightness only.** The map takes the picture's brightness through the look's frame read. The grade is not used for thermal.

## How to add it

What you need first: the look effect's frame read, which gives the 80 x 60 grid (see [Exposure and grade [look]](look.md)), and a 640 x 480 screen. The overlays are sized to 640 x 480.

### At load

1. `sh4der_visor_init(&vg)` returns 0, or -1 when video memory is short. It makes the thermal map's texture, four layer headers, and the grain and scanline textures. The layer, grain, scanline and vignette headers are translucent.
2. `sh4der_visor_preset(SH4DER_VISOR_NIGHT, &vd)` copies the mode's row into `vd`. For thermal it also fits the grade. `SH4DER_VISOR_OFF` is not a preset and returns -1.
3. Make the two tiles and load them. `sh4der_visor_noise_grid(grain, vd.grain)` fills 32 x 32 `uint16_t` values. Load them with `pvr_txr_load(grain, vg.grain_tex, SH4DER_VISOR_GRAIN_BYTES)`. `sh4der_visor_scan_grid(scan, vd.scanline)` fills 8 x 8 values, loaded with `SH4DER_VISOR_SCAN_BYTES`. The strength is baked into each tile, so rebuild and load a tile when its amount changes.
4. `sh4der_visor_lut(lut)` fills the 64-entry brightness table, for thermal.

### Each frame

1. `amount = sh4der_visor_fade(&vf, on, dt)`. `on` is 1 to bring the visor up and 0 to take it down. When `amount` is 0, draw none of the visor.
2. For night and amber: `sh4der_visor_grade(&vd, amount, &gr)`, then `n = sh4der_look_solve(&gr, layers)`.
3. For thermal: `sh4der_visor_thermal_grid(lut, grid, texels)` on the 80 x 60 grid, then `sh4der_focus_upload(&vg.thermal, texels)`.
4. In the translucent list, after the world is drawn: the grade with `sh4der_visor_draw_grade(&vg, layers, n)` (night and amber) or `sh4der_visor_draw_thermal(&vg, amount)` (thermal). Then `sh4der_visor_draw_grain(&vg, frame)`, `sh4der_visor_draw_scanline(&vg)` and `sh4der_visor_draw_vignette(&vg, vd.vignette, amount)`.

### Code sketch

```c
#include <kos.h>
#include "sh4der_visor.h"

static sh4der_visor_gpu_t vg;
static sh4der_visor_desc_t vd;
static sh4der_visor_fade_t vf;                          /* t starts at 0: the visor is off */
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

/* Inside the translucent list, after the world. grid: the look's 80 x 60 RGB565 read. */
void visor_draw(int on, float dt, const uint16_t *grid, unsigned frame) {
    sh4der_look_grade_t gr;
    sh4der_look_layer_t layers[SH4DER_LOOK_LAYERS];
    const float amount = sh4der_visor_fade(&vf, on, dt);
    int n = 0;

    if (amount <= 0.0f) return;                          /* off: no draws */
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

From the README "Visor tuning" table and the header's `#define`s.

| Macro | Default | What it does |
| --- | --- | --- |
| `SH4DER_VISOR_FADE_IN_S` | 0.25 | Seconds from off to on |
| `SH4DER_VISOR_FADE_OUT_S` | 0.40 | Seconds from on to off |
| `SH4DER_VISOR_GRAIN_TEX` | 32 | Grain tile side, pixels (a power of 2) |
| `SH4DER_VISOR_GRAIN_SPEED_U` | 0.37 | Grain move each frame, tile widths across |
| `SH4DER_VISOR_GRAIN_SPEED_V` | 0.61 | Grain move each frame, tile widths down |
| `SH4DER_VISOR_SCAN_TEX` | 8 | Scanline tile side, texels (a power of 2) |
| `SH4DER_VISOR_SCAN_PX` | 2 | Pixels for each scanline texel row |
| `SH4DER_VISOR_VIG_R` | 280.0 | Vignette clear disc radius, pixels |
| `SH4DER_VISOR_VIG_FEATHER` | 200.0 | Vignette falloff, pixels |
| `SH4DER_VISOR_Z` | 1.0 | Depth of the overlays. The list's sort value is yours. |

The three shipped looks, from the header's preset table:

| Mode | Grain | Bloom | Vignette | Scanline | Grade |
| --- | --- | --- | --- | --- | --- |
| NIGHT | 0.25 | 0.35 | 0.45 | 0.15 | gain (0.30, 1.00, 0.35), lift (0.00, 0.05, 0.00) |
| AMBER | 0.20 | 0.20 | 0.40 | 0.25 | gain (1.00, 0.62, 0.10), lift (0.02, 0.01, 0.00) |
| THERMAL | 0.10 | 0.25 | 0.30 | 0.00 | fitted from the thermal ramp |

The thermal ramp's three stops are in the header: cold (0.02, 0.02, 0.20), middle (0.95, 0.25, 0.05) and hot (1.00, 0.95, 0.80).

## Pitfalls

- **A fade of 0 draws nothing.** Check the amount first and skip the draws.
- **Thermal skips the grade.** For `vd.thermal`, the map replaces the grade. Do not draw the grade layers for it.
- **Tiles bake their strength.** The grain and scanline amounts are inside the tiles, not in the draw calls. After you change `vd.grain` or `vd.scanline`, build the tile again and load it.
- **Bloom is a number here.** Your bloom pass reads `vd.bloom`.
- **The thermal map is last frame's picture, on a coarse grid.** Expect a soft, blocky thermal look.
- **The overlays are sized to 640 x 480.** The quads and the vignette use the focus screen size. A 320 x 240 screen needs its own sizes.
- **Draw in the translucent list, after the world.** The overlay headers are translucent.
- **Set-up order.** Call `sh4der_visor_preset` before the grain and scanline tiles, because the tiles are built from `vd`. The tiles and the LUT start blank, so the program must fill and load them.
- **Video memory.** The visor needs about 16 KB for the thermal map, 2 KB for the grain tile and 128 bytes for the scanline tile. The thermal texels you pass in are 16 KB of RAM.
- **Init can fail.** `sh4der_visor_init` returns -1 when video memory is short. Then draw none of the visor.
- **No free call.** The header has no call that gives the visor's video memory back. Call `sh4der_visor_init` once, not every frame.

## Related

- [Exposure and grade [look]](look.md): the grade and the frame read the visor uses.
- [Fake focus blur [focus]](focus.md): the thermal texture and the vignette mesh come from the focus effect.
- [Screen overlays [lens]](lens.md): a vignette, grain and flash without a device look.
- [Old film wear [film]](film.md): flicker, scratches and dust for an old-film look, a different wear on the same picture.
- [Genre guide: camera and screen](../start-here/genre-camera-and-screen.md), [What do you want to make?](../start-here/what-do-you-want.md).
