---
title: "Old film wear [film]"
tags: [effect, film, overlay]
updated: 2026-12-06
sources: [include/sh4der_film.h, test/film_test.c, README.md effect table]
---
# Old film wear [film]

**What you will learn:** how to make a clean picture look like old film running through a projector, and what each setting changes.
**For:** a programmer making a newsreel, a flashback, a silent-film scene or a found-footage look.

## What it is

This effect lays the wear of old film over a picture you have already drawn. It stores nothing from one frame to the next: every value is worked out from the current time and a seed number. So if you pause, rewind or loop a scene, the same wear appears at the same moment every time.

**What it looks like:** the brightness wobbles by a few per cent, thin scratches come and go, dust specks pop up, and the whole picture shakes by about a pixel. The wobble is kept slow and small on purpose, because a fast on-and-off flicker looks like a strobe light.

## The four kinds of wear

| Part | What you see | Call |
|---|---|---|
| **Flicker** | The brightness of the whole picture wanders, as an old projector lamp does. You draw it as one rectangle over the whole screen with a multiply blend (the screen's colour is multiplied by the rectangle's colour, so it can only darken or tint). It can also carry a warm tint. | `sh4der_film_exposure`, `sh4der_film_exposure_argb` |
| **Scratches** | A few thin vertical lines, light or dark. Each lives for a fraction of a second and drifts sideways. | `sh4der_film_scratch` |
| **Specks** | A handful of dust specks, 1 to 3 pixels across, mostly dark. They jump to new places on every tick. A tick is one step of the effect's own clock, 60 per second by default. | `sh4der_film_specks` |
| **Gate weave** | The whole picture wanders by up to a pixel sideways and up and down, as film does when it sits loosely in the projector's gate. | `sh4der_film_weave` |

## Try this first

1. At load, call `sh4der_film_init(&f, 640.0f, 480.0f)`. Its default settings are mild on purpose.
2. Every frame, with `t` the time in seconds, draw a full-screen rectangle in the colour `sh4der_film_exposure_argb(&f, t, NULL, 0.0f)` with a multiply blend.
3. Call `sh4der_film_weave(&f, t, &dx, &dy)` and add the two offsets to your projection centre (the screen point your 3D camera projects onto, usually the middle of the screen).
4. Draw each live scratch (slots 0 to 2) and the specks as small untextured quads on the translucent list (the list of blended polygons; see the [glossary](../glossary.md)).
5. For the full look, add the vignette and grain from [Screen overlays](lens.md).

Header: [include/sh4der_film.h](../../include/sh4der_film.h).

## How to add it

1. **At load:** call `sh4der_film_init(sh4der_film_t *f, float width, float height)`. Change any field you want (see the settings below). Then check the settings with `sh4der_film_valid(&f)`. It returns 0 if any field is outside its allowed range, for example a flicker that is too deep or too fast. With settings like that, every other call gives "no wear".
2. **Flicker, every frame:** call `uint32_t c = sh4der_film_exposure_argb(&f, t, tint, strength)`. `tint` is three multipliers from 0 to 1 (the colour of the film base), or `NULL` for none. `strength`, from 0 to 1, is how much of the tint is mixed in. Draw one full-screen rectangle in colour `c`, blended so the result is the frame times that colour. If you want the bare brightness multiplier for something else, `sh4der_film_exposure(&f, t)` gives it.
3. **Weave:** call `sh4der_film_weave(&f, t, &dx, &dy)` and add `dx` and `dy` to the picture's projection centre only. Leave captions, titles and masks where they are, just as a projector's own mask stays still.
4. **Scratches:** for each `slot` from 0 to `SH4DER_FILM_SCRATCH_SLOTS - 1`, call `sh4der_film_scratch(&f, slot, t, &s)`. If it returns non-zero, draw a line one pixel wide and the full height of the screen at column `s.x`, with alpha `s.alpha`. Make it white when `s.light` is 1 and black when it is 0.
5. **Specks:** declare `sh4der_film_speck_t sp[SH4DER_FILM_SPECKS_MAX];` and call `unsigned n = sh4der_film_specks(&f, t, sp, SH4DER_FILM_SPECKS_MAX);`. For each of the `n` specks, draw a square with side `sp[i].size` at `sp[i].x, sp[i].y`, alpha `sp[i].alpha`, white or black according to `sp[i].light`.

The time can run from 0 to `SH4DER_FILM_TIME_MAX_S` (an hour). If your clock runs longer, wrap it into that range first.

## Settings

The limits, as macros in the header:

| Macro | Value | Meaning |
|---|---|---|
| `SH4DER_FILM_SCRATCH_SLOTS` | 3 | The most scratches alive at once |
| `SH4DER_FILM_SPECKS_MAX` | 12 | The most specks per tick |
| `SH4DER_FILM_FLICKER_MAX` | 0.04 | The deepest flicker accepted (8 % from darkest to brightest) |
| `SH4DER_FILM_RATE_MAX_HZ` | 3.0 | The fastest flicker accepted, in hertz |
| `SH4DER_FILM_WEAVE_MAX_PX` | 2.0 | The largest weave accepted, in pixels |
| `SH4DER_FILM_TIME_MAX_S` | 3600 | The largest time accepted, in seconds |

The fields `sh4der_film_init` fills in, with their defaults:

| Field | Default | Meaning |
|---|---|---|
| `tick_hz` | 60 | Ticks per second. Scratch lives and speck places change on a tick. |
| `flicker` | 0.025 | How deep the flicker is: the brightness swings 5 % from darkest to brightest |
| `flicker_hz_a`, `flicker_hz_b` | 1.3, 2.1 | The speeds of the two sine waves that make the flicker |
| `weave_px`, `weave_hz` | 1.0, 2.3 | How far and how fast the picture weaves |
| `scratch_light` | 0.8 | The share of scratches that are light |
| `scratch_alpha_lo`, `_hi` | 0.20, 0.40 | The range of scratch alpha |
| `scratch_drift` | 1.0 | How far a scratch drifts sideways per tick, in pixels |
| `scratch_min`, `scratch_max` | 6, 20 | How long a scratch lives, in ticks |
| `specks_min`, `specks_max` | 6, 12 | How many specks appear per tick |
| `speck_dark` | 0.75 | The share of specks that are dark |
| `keep_x0`, `keep_x1` | 0, 0 | A range of columns where no scratch appears (none by default) |
| `keep_y0`, `keep_y1`, `keep_specks` | 0, 0, 0 | A band of rows that gets at most `keep_specks` specks (none by default) |
| `seed` | 1 | Chooses where and when the wear falls |

## Pitfalls

- **Keep the flicker limits.** The 8 % and 3 Hz caps stop the flicker looking like a strobe. `sh4der_film_valid` refuses settings past them, and every call then gives no wear. Note that `sh4der_film_exposure_argb` does not check the settings itself. With no tint, the colour it returns for bad settings is white, so the picture is unchanged. With a tint, it still returns that tint, so pass a tint only with settings that passed the check.
- **Do not weave the captions.** Only the picture moves; text and masks stay still.
- **Keep scratches off the subject.** Set `keep_x0` and `keep_x1` around a face or some text. Where text must stay readable, set a band of rows with `keep_y0`, `keep_y1` and `keep_specks`.
- **The flicker rectangle covers the whole screen**, so it costs one full-screen blended draw every frame.

## See also

- [Screen overlays](lens.md): the vignette and grain that go well with it.
- [Budgets](../limits/budgets.md)
