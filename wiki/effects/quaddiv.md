---
title: "Divide by Interpolation: Many Divides Worked Out by the Texture Unit"
tags: [effect, quaddiv, divide, perspective, render-target, read-back, routine]
updated: 2026-12-08
sources: [include/sh4der_quaddiv.h, test/quaddiv_test.c, demo/pvrhacks/ph_div.h, demo/pvrhacks/ph_s12.c, wiki/reference.md "The quaddiv routine", wiki/research/pvr-fixed-function-hacks.md, wiki/research/pvr-vertex-work.md]
---
# Divide by Interpolation: Many Divides Worked Out by the Texture Unit

**What you will learn:** how to have the PVR work out n / d for a few hundred numbers in one small render pass, read the answers back as numbers, and check every one; the two precisions you can choose; the calls in order; and what goes wrong when a step is off.
**For:** a programmer who wants the divide of a projection (a screen x and y from x / w and y / w), or any batch of ratios, handed off from the SH-4, and who can afford a render target pass and a wait for it.

> **In plain words.** The PVR keeps every texture straight in perspective. To do that it carries U/w and 1/w across each polygon and divides one by the other at every pixel. Draw a polygon one pixel wide whose left side has 1/w = p and U = 0, and whose right side has 1/w = q and U = 1. At the pixel's centre the chip works out U = q / (p + q), which is a divide. Choose p and q from the numbers you want divided, point the polygon at a texture whose texels hold their own position as a number, and the pixel it writes is the answer. Read the render target back and you have one answer per pixel. In the NEON GRID scene of the PVR hacks disc, a floor of magenta lines placed this way scrolls toward a striped sun, with the SH-4's own answer drawn over it as a thin cyan wire.

## Try this first

These are the header's defaults (README "Quaddiv tuning"):

| Setting | Value |
|---|---|
| Passes | One: the coarse pass (`wraps` 1, texture row 0), an answer to one part in 1,024 of the range |
| `SH4DER_QUADDIV_TW` | `1024u` texels across the function texture |
| `SH4DER_QUADDIV_MARGIN` | `0.001f`: p and q must each be at least this share of p + q |
| Target | RGB565, one pixel per divide, dithering off |

1. At load: build the function texture with `sh4der_quaddiv_texels` (it comes out twiddled) and copy it to video memory as it is; compile `sh4der_quaddiv_hdr(&hdr, tex, 1)`; set a range with `sh4der_quaddiv_range(&r, lo, hi)`; place one triangle per divide with `sh4der_quaddiv_tri(tri[i], x, y, 1, 0)`.
2. Each frame: `sh4der_quaddiv_pq(&r, n, d, &p, &q)` and `sh4der_quaddiv_set(tri[i], p, q)` for each number; render the target; wait; download it; `sh4der_quaddiv_answer(&r, sh4der_quaddiv_t1(pixel))` for each pixel.

Header: [sh4der_quaddiv.h](../../include/sh4der_quaddiv.h). The test program is `test/quaddiv_test.c`, run by `make test`. The client is the NEON GRID scene of the PVR hacks disc (`demo/pvrhacks/ph_s12.c`, its plain-C scene and the check's expected result in `ph_div.h`). Guide: [Genre guide: tools and safety](../start-here/genre-tools-and-safety.md).

## What it does

For a numerator n and a denominator d above 0, and a range [lo, hi] the answer is expected in, `sh4der_quaddiv_pq` gives

- b = (2n - (lo + hi) d) / (hi - lo), with the divide by (hi - lo) worked out once when the range is set;
- p = d - b and q = d + b.

Then q / (p + q) = (n / d - lo) / (hi - lo): the place of n / d in the range, 0 at lo and 1 at hi. The SH-4 does two multiplies and two adds per number; the PVR does the divide.

The triangle (`sh4der_quaddiv_tri`) sits on one pixel. Its two left corners are the pixel's top-left and bottom-left and carry p; its right corner is the middle of the pixel's right edge and carries q. Its 1/w and U are the same planes a one-pixel quad would have, and the pixel's centre lies inside it, so the chip samples U = q / (p + q) there. A quad split into two triangles would run its diagonal through that centre, which is why each divide is one triangle.

The function texture is 1,024 x 8 RGB565 texels. Texel k of row 0 holds the middle of its step, (k + 0.5) / 1,024, as a 16-bit fraction. Rows 1, 2 and 3 have 256, 64 and 16 steps; rows 4 to 7 repeat 0 to 3. The texture is twiddled, the chip's own layout for textures that tile, so the fine pass can run U past 1 and have it repeat. Point sampled with the texture's colour as it is (`PVR_TXRENV_REPLACE`), and with dithering off, the 16 bits arrive in the target unchanged.

| Pass | U across the triangle | What the pixel holds | Read with |
|---|---|---|---|
| Coarse | 0 to 1, clamped | the answer's step out of 1,024 (or 256, 64, 16 by row) | `sh4der_quaddiv_t1(hc)` |
| Fine | 0 to `SH4DER_QUADDIV_FINE`, repeating | the low ten bits of the answer's step out of 8,192 | `sh4der_quaddiv_t2(hc, hf)` with the coarse pixel |

The fine pass alone cannot tell which turn of the texture it landed in; the coarse pixel says which. The two together give one part in 8,192 of the range, even with the coarse pass on a row of 16 steps, because the fine pass needs the coarse answer only to within half a turn.

## When to use it

- Screen places for a grid of points: x / w and y / w for a floor, a terrain patch or a particle field, when the SH-4's time is short.
- A batch of ratios read back as numbers: a slope, a parameter along a line, a table index.
- A teaching or test scene that shows how the chip's perspective correction works.
- Not for a frame that cannot wait: the answers come only after the target is rendered and downloaded. Use them a frame late, or accept the wait.
- Not for a number whose denominator can be 0 or negative, such as a point behind the camera: cut those on the SH-4 first.

## How to add it

What you need: a render target with one pixel per divide (and one more per divide for the fine pass), the function texture (16 KB of video memory), and `sh4der_pvrx_vram_download` from [PVR Extensions](pvrx.md).

### At load

1. `sh4der_quaddiv_texels(texels)` into `SH4DER_QUADDIV_TW` x `SH4DER_QUADDIV_TH` 16-bit texels, 32-byte aligned. They come out already twiddled (`sh4der_quaddiv_index` gives each texel's place), so copy them to video memory as they are with `pvr_txr_load`.
2. `sh4der_quaddiv_hdr(&hdr_coarse, tex, 1)` and, for the fine pass, `sh4der_quaddiv_hdr(&hdr_fine, tex, SH4DER_QUADDIV_FINE)`. Check each with `sh4der_poly_hdr_ok`.
3. An RGB565 render target large enough for every divide's pixel.
4. `sh4der_quaddiv_range` for each kind of answer, a little wider than the numbers you expect: for a screen x, half a screen past each side.
5. `sh4der_quaddiv_tri` for each divide, each on its own pixel, with `wraps` 1 for the coarse pass and `SH4DER_QUADDIV_FINE` for the fine. To use a coarser row, change the triangles' V with `sh4der_quaddiv_v(row)`.

### Each frame

6. For each number, `sh4der_quaddiv_pq`, then `sh4der_quaddiv_set` on its coarse triangle and its fine triangle. A 0 from `sh4der_quaddiv_pq` means the answer is outside the range: p and q are set to 1, so the triangle is harmless to send, but do not use its answer.
7. Turn dithering off (`vid_set_dithering(false)`) for as long as the scene uses the target.
8. Render the target: its opaque list, the coarse header and its triangles, then the fine header and its triangles.
9. Wait for the render, then `sh4der_pvrx_vram_download` the target into 32-byte aligned RAM.
10. For each number, `sh4der_quaddiv_t1` of its coarse pixel, or `sh4der_quaddiv_t2` of both pixels, then `sh4der_quaddiv_answer(&r, t)`.

### Code sketch

```c
#include "sh4der_quaddiv.h"
#include "sh4der_pvrx.h"

#define N 256u   /* divides; the target is 32 x 16, one pixel each */

static uint16_t texels[SH4DER_QUADDIV_TW * SH4DER_QUADDIV_TH] __attribute__((aligned(32)));
static sh4der_sqsend_rec_t tri[N][3] __attribute__((aligned(32)));
static uint16_t back[32 * 16] __attribute__((aligned(32)));
static pvr_poly_hdr_t hdr;
static pvr_ptr_t tex, target;
static sh4der_quaddiv_range_t rx;

void div_load(void) {
    unsigned i;

    sh4der_quaddiv_texels(texels);
    tex = pvr_mem_malloc(sizeof texels);
    pvr_txr_load(texels, tex, sizeof texels);
    target = pvr_mem_malloc(32 * 16 * 2);
    sh4der_quaddiv_hdr(&hdr, tex, 1u);
    sh4der_quaddiv_range(&rx, -320.0f, 960.0f);
    for (i = 0; i < N; i++) sh4der_quaddiv_tri(tri[i], (float)(i % 32u), (float)(i / 32u), 1u, 0u);
}

/* screen x = 320 + f x / z for each point, read back as numbers */
void div_frame(const float *x, const float *z, float f, float *sx) {
    float p, q;
    uint8_t ok[N];
    unsigned i;

    for (i = 0; i < N; i++) {
        ok[i] = (uint8_t)sh4der_quaddiv_pq(&rx, f * x[i] + 320.0f * z[i], z[i], &p, &q);
        sh4der_quaddiv_set(tri[i], p, q);
    }
    sh4der_pvrx_wait_idle();
    pvr_scene_begin_rtt(target, 32, 16, 32);
    pvr_list_begin(PVR_LIST_OP_POLY);
    pvr_prim(&hdr, sizeof hdr);
    pvr_prim(tri, sizeof tri);
    pvr_list_finish();
    sh4der_pvrx_scene_finish();
    sh4der_pvrx_wait_idle();
    sh4der_pvrx_vram_download(back, target, sizeof back, SH4DER_PVRX_AREA_64, SH4DER_PVRX_END_POLL, SH4DER_PVRX_DMA_US);
    for (i = 0; i < N; i++)
        if (ok[i]) sx[i] = sh4der_quaddiv_answer(&rx, sh4der_quaddiv_t1(back[i]));
}
```

`pvr_scene_begin_rtt` needs a current KallistiOS; on an older one, `pvr_scene_begin_txr` does the same job. The NEON GRID scene does the same with a 64 x 32 target (a row of 64 pixels holds coarse x, coarse y, fine x and fine y for 16 corners) and a 16 x 16 grid.

## Settings

| Name | Value | What it does |
|---|---|---|
| `SH4DER_QUADDIV_TW` | `1024u` | The function texture's width: the coarse pass's steps across the range |
| `SH4DER_QUADDIV_TH` | `8u` | The function texture's height: rows of steps |
| `SH4DER_QUADDIV_ROWS` | `4u` | Rows with their own steps: 1,024, 256, 64 and 16 |
| `SH4DER_QUADDIV_FINE` | `8u` | How many times the fine pass's U runs across the texture: the fine answer has `FINE` x 1,024 steps |
| `SH4DER_QUADDIV_MARGIN` | `0.001f` | p and q must each be at least this share of p + q, so an answer at the very edge of the range is refused |

## Variants

| Variant | What changes |
|---|---|
| One texture | The coarse pass alone: one pixel per answer, a step of (hi - lo) / 1,024. |
| Two textures | The coarse pass and the fine pass: two pixels per answer, a step of (hi - lo) / 8,192. |
| Coarse steps | The coarse triangles' V on row 1, 2 or 3: 256, 64 or 16 steps. With one texture the answers snap to a coarse lattice (a grid drawn this way wobbles like a pencil sketch); with two, the answer is as fine as before. |
| Used a frame late | Draw with last frame's read-back and do not wait for this frame's: the pass runs while the screen is drawn. In the NEON GRID scene the left and right buttons show the lines drawn one or more frames late. |
| A changing field of view | Multiply the focal length into n each frame (the NEON GRID scene's dolly zoom). The function texture and the triangles do not change. |

## What each mistake looks like

The NEON GRID scene has a key for each dial.

| Mistake | What you see |
|---|---|
| Dithering left on while the target renders | The dither changes the low bits of each colour channel, and those bits are part of the answer: some answers move by a step, some by tens of steps, so the lines shimmer and jump. |
| The function texture filtered (bilinear) | Each answer is a blend of two texels' channels. Where neighbouring texels differ only in green the blend lands near one of them; where a carry changes red as well, it lands far off, so a line jumps now and then. |
| The fine pass with U clamped | Every fine answer past the first turn is the last texel: the fine places pile up at one edge of each block. |
| A one-pixel quad split into two triangles | The diagonal runs through the pixel's centre, so the chip's rule for a sample exactly on an edge decides whether either triangle writes it. Where neither does, the pixel keeps the background's colour and the answer is nonsense. |
| The range too narrow | Answers near its edges are refused and their lines left out: gaps at the sides of the floor. |
| The range far too wide | Each step covers several pixels: the lines move in jumps. |
| A point behind the camera sent | d is 0 or negative: `sh4der_quaddiv_pq` refuses it, and the line to it goes missing unless the scene keeps such points out of view. |

## Pitfalls

- **p and q must both be positive.** The chip mishandles a negative 1/w. `sh4der_quaddiv_pq` refuses anything outside the range, which also keeps p and q positive; never send your own p and q without the same test.
- **Pick the range from what you draw.** An answer outside the range is not wrong, it is missing. Make the range a little wider than every answer you will use, and no wider: each step of the answer is the range over 1,024.
- **The sample point.** KallistiOS samples at each pixel's centre. If a program changes that, the triangle must move by half a pixel, or every answer moves.
- **The read-back costs a wait.** The SH-4 waits for the render and the download before it can use the answers. Draw a frame late if that wait matters.
- **The function texture is twiddled.** `sh4der_quaddiv_texels` writes the twiddled order and the header compiles the texture as twiddled RGB565. Loading the texels through a call that twiddles them a second time (`pvr_txr_load_ex` without `PVR_TXRLOAD_FMT_TWIDDLED`) scrambles the steps.
- **Keep culling off.** `sh4der_quaddiv_hdr` turns it off. With culling on, the chip also drops polygons smaller than a set size, and each divide's triangle covers half a pixel.
- **Keep each divide on its own pixel.** Two triangles on one pixel leave only the later one's answer.

## Related

- [PVR Extensions](pvrx.md): the render-done wait and the download the read-back uses.
- [Turning objects from pre-drawn views (baked views)](bakeview.md): another way to move projection work to the PVR, through a texture filter.
- [Voronoi Cells from the Depth Test](cells.md): another render target read back and checked number by number.
- [PVR fixed-function hacks research](../research/pvr-fixed-function-hacks.md): the research page this routine comes from.
- [Genre guide: tools and safety](../start-here/genre-tools-and-safety.md).
