---
title: "Old film wear [film]"
tags: [effect, film, overlay]
updated: 2026-12-06
sources: [include/sh4der_film.h, test/film_test.c, README.md effect table]
---
# Old film wear [film]

**What you will learn:** how to make a clean picture look like old film running through a projector.
**For:** a programmer making a newsreel, a flashback, a silent-film scene or a found-footage look.

## What it is

It lays the wear of old film over a finished picture. Nothing is stored: every value comes from the time and a seed, so a paused, rewound or looped scene shows the same wear at the same moment.

**What it looks like:** the brightness wobbles a few per cent, thin scratches come and go, dust specks pop up, and the whole picture shakes by about a pixel. The wobble is kept slow and small on purpose, because a fast on-and-off flicker reads as a strobe.

## The parts

| Part | What it does | Call |
|---|---|---|
| **Flicker** | The whole picture's brightness wanders, as an old projector lamp does. One full-screen multiply rectangle a frame, which can also carry a warm tint. | `sh4der_film_exposure`, `sh4der_film_exposure_argb` |
| **Scratches** | A few thin vertical lines, light or dark, each alive a fraction of a second, drifting sideways. | `sh4der_film_scratch` |
| **Specks** | A handful of dust specks a tick, 1 to 3 pixels, mostly dark, at new places each tick. | `sh4der_film_specks` |
| **Gate weave** | The picture wanders up to a pixel in x and y. | `sh4der_film_weave` |

## Try this first

1. At load: `sh4der_film_init(&f, 640.0f, 480.0f)`. Its defaults are mild on purpose.
2. Each frame, with `t` the time in seconds: draw a full-screen rectangle in colour `sh4der_film_exposure_argb(&f, t, NULL, 0.0f)` with a multiply blend.
3. Add `sh4der_film_weave(&f, t, &dx, &dy)` to your projection centre.
4. Draw each live scratch (slots 0 to 2) and the specks as small untextured quads on the translucent list.
5. Add the vignette and grain from [Screen overlays](lens.md) for the full look.

Header: [include/sh4der_film.h](../../include/sh4der_film.h).

## How to add it

1. **At load:** `sh4der_film_init(sh4der_film_t *f, float width, float height)`. Change any field you want (see Settings), then check the block with `sh4der_film_valid(&f)`: it returns 0 for any block with a field outside its range (a flicker too deep or too fast among them), and every other call then gives "no wear".
2. **Flicker, each frame:** `uint32_t c = sh4der_film_exposure_argb(&f, t, tint, strength)`. `tint` is three multipliers 0 to 1 (the film base's colour, or `NULL`), `strength` 0 to 1 how much of it is mixed in. Draw one full-screen rectangle in that colour, blended frame x colour. `sh4der_film_exposure(&f, t)` gives the bare brightness multiplier if you want to use it elsewhere.
3. **Weave:** `sh4der_film_weave(&f, t, &dx, &dy)`. Add `dx`, `dy` to the picture's projection centre only. Leave captions, titles and masks still, as a projector's own mask is.
4. **Scratches:** for `slot` 0 to `SH4DER_FILM_SCRATCH_SLOTS - 1`: `if (sh4der_film_scratch(&f, slot, t, &s))` draw a line one pixel wide at column `s.x`, full height, alpha `s.alpha`, white when `s.light` is 1, black when 0.
5. **Specks:** `sh4der_film_speck_t sp[SH4DER_FILM_SPECKS_MAX]; unsigned n = sh4der_film_specks(&f, t, sp, SH4DER_FILM_SPECKS_MAX);` then a square of side `sp[i].size` at `sp[i].x, sp[i].y`, alpha `sp[i].alpha`, white or black by `sp[i].light`.

Time runs from 0 to `SH4DER_FILM_TIME_MAX_S` (an hour). Fold a longer clock into that range first.

## Settings

The macros in the header:

| Macro | Value | Meaning |
|---|---|---|
| `SH4DER_FILM_SCRATCH_SLOTS` | 3 | Scratches alive at once at most |
| `SH4DER_FILM_SPECKS_MAX` | 12 | Most specks a tick |
| `SH4DER_FILM_FLICKER_MAX` | 0.04 | Deepest flicker accepted (8 % peak to peak) |
| `SH4DER_FILM_RATE_MAX_HZ` | 3.0 | Fastest flicker rate accepted, hertz |
| `SH4DER_FILM_WEAVE_MAX_PX` | 2.0 | Largest weave accepted, pixels |
| `SH4DER_FILM_TIME_MAX_S` | 3600 | Largest time taken, seconds |

The defaults from `sh4der_film_init`:

| Field | Default | Meaning |
|---|---|---|
| `tick_hz` | 60 | Ticks a second; scratch lives and speck places change on a tick |
| `flicker` | 0.025 | Brightness swings 5 % peak to peak |
| `flicker_hz_a`, `flicker_hz_b` | 1.3, 2.1 | The two flicker sines' rates |
| `weave_px`, `weave_hz` | 1.0, 2.3 | Weave size and rate |
| `scratch_light` | 0.8 | Share of scratches that are light |
| `scratch_alpha_lo`, `_hi` | 0.20, 0.40 | Scratch alpha range |
| `scratch_drift` | 1.0 | Sideways drift a tick, pixels |
| `scratch_min`, `scratch_max` | 6, 20 | Scratch life, ticks |
| `specks_min`, `specks_max` | 6, 12 | Specks a tick |
| `speck_dark` | 0.75 | Share of specks that are dark |
| `keep_x0`, `keep_x1` | 0, 0 | Columns with no scratch (none by default) |
| `keep_y0`, `keep_y1`, `keep_specks` | 0, 0, 0 | A band of rows with at most `keep_specks` specks (none by default) |
| `seed` | 1 | Picks where and when the wear falls |

## Pitfalls

- **Keep the flicker limits.** The 8 % and 3 Hz caps stop it reading as a strobe. `sh4der_film_valid` refuses a block past them, and every call then gives no wear. `sh4der_film_exposure_argb` does not check the block itself: with no tint the flicker colour comes out white, so the picture is not changed; with a tint it still returns that tint, so pass a tint only with a valid block.
- **Do not weave the captions.** Only the picture moves; text and masks stay still.
- **Keep scratches off the subject.** Set `keep_x0` and `keep_x1` round a face or text; set a row band with `keep_y0`, `keep_y1` and `keep_specks` where text must stay readable.
- **The flicker rectangle covers the whole screen**, so each frame it is one full-screen blended draw.

## See also

- [Screen overlays](lens.md): the vignette and grain that pair with it.
- [Budgets](../limits/budgets.md)
