---
title: "Rising lights [rise]: lights that lift off one by one and settle as stars"
tags: [effect, rise]
updated: 2026-12-06
sources: [include/sh4der_rise.h, test/rise_test.c, README.md effect table, README.md "The rise effect", README.md "Rise tuning", demo/matchlight/matchlight.c]
---
# Rising lights [rise]: lights that lift off one by one and settle as stars

**What you will learn:** what the rise effect draws, how each light's life (sitting on its source, rising, and resting as a star) is worked out from the time, and how to add a field of lights to a program: the calls in order, the settings, and the mistakes to avoid.
**For:** a programmer who wants lanterns let go into the sky, candles that turn into stars, or fireflies leaving a bush.

> **In plain words.** Little points of light sit on their sources: a lantern, a candle, a bush. Then each one lifts off, one after another, drifts up with a slight sway, gets smaller and cooler, and comes to rest high in the sky as a star that twinkles. The program keeps no list of where each light is. Instead it asks "where is light number 7 at 12.5 seconds?", and the answer comes from the light's number and the time. The same question always gets the same answer. Words you may not know are in the [glossary](../glossary.md).

## Try this first

Start from the defaults that `sh4der_rise_init` sets, and change only what you need.

1. Call `sh4der_rise_init(&p)` once, at load. The defaults are: `stagger` 0.4 s, `jitter` 3.0 s, `rise_time` 6.0 s, `sky_y` 60, `sky_band` 20, `sky_spread` 40 (world units), `size0` 2.0 and `size1` 0.5.
2. To keep the lift-off order the same as the index order, set `jitter` no larger than `stagger`. At the defaults the jitter (3.0 s) is larger than the stagger (0.4 s), so the order shuffles. That suits fireflies; lanterns going up in turn need a smaller jitter.
3. Set `sky_y` above where your lights start. Lights rise only when the sky is above their source.
4. `SH4DER_RISE_TWINKLE_IN` 1.0 (seconds) is how long a star's twinkle takes to fade in after it arrives, so its brightness does not jump. Leave it unless the twinkle pops.
5. Keep the lights spread out on the screen (see Pitfalls).

Header: [sh4der_rise.h](../../include/sh4der_rise.h). The test program is `test/rise_test.c`, run by `make test`. Guides: [What do you want to make?](../start-here/what-do-you-want.md) (the row "Lanterns that lift off and become stars") and [Water and weather](../start-here/genre-water-and-weather.md).

## What it does

Each light goes through three phases. Which phase it is in depends on its index `i` and on the time `t`, in seconds.

- **Sitting.** Before its lift-off time, and at every time below 0, it sits exactly on its source, at the start size, colour and brightness.
- **Rising.** It moves from its source to its spot in the sky along a smooth curve. Its size, colour and brightness change from the start values to the end values. A sideways sway drifts it. The sway is zero at lift-off and at arrival.
- **Resting as a star.** Once it arrives, it stays at its spot, at the end size and colour. Its brightness twinkles.

The lift-off time is `i` times `stagger`, plus a share of `jitter` picked by a hash. A hash is a fixed scramble of numbers: the same input always gives the same output. Each light's sky spot is a hashed point up to `sky_spread` sideways from its source, at a hashed height inside the band from `sky_y` up to `sky_y + sky_band`. The seed (`seed`) changes every hash, so a new seed gives a new sky.

The header works out only the positions, sizes, colours and brightness. The caller draws them. Each light becomes a square that faces the camera, with a soft dot texture, added on top of the picture.

## When to use it

- A field of small lights that leave a surface and settle in the sky: lanterns let go, candles turning into stars, fireflies leaving a bush, sparks that become a night sky.
- When the lights must sit still, lift off in turn and settle, all driven by one clock.
- Not for a light that must follow a moving object. It lifts from a fixed source. The effect has no physics: the path is fixed by the source, the index and the time.
- For specks that drift with no start and no end, use [Drifting specks [motes]](motes.md).

## How to add it

What you need: a soft round texture of a dot in video memory, your light sources as world positions, a clock in seconds, and the camera's right and up axes in world space. SH4ZAM linked: a separate maths library, by another author, that this library depends on.

### At load

1. Call `sh4der_rise_init(&p)` on a `sh4der_rise_params_t`. Then change its fields (see the table below) and set `p.seed`.
2. Keep the sources in an array: `float src[N][3]`, one world position for each light. Keep `N` fixed: see Pitfalls.
3. Compile a translucent header for the lights once: additive (source alpha and one), with the dot texture and depth write off, so the lights do not hide what is behind them.

### Each frame, inside the translucent list

4. Pass `t`, the seconds since the effect began. If `t` is not a number, `sh4der_rise_light` and `sh4der_rise_done` return 0.
5. For each light `i`, call `sh4der_rise_light(&p, i, src[i], t, &l)`. It fills `l` and returns 1. For bad settings, a NULL pointer or a bad time, it returns 0 and writes nothing: skip that light.
6. `sh4der_rise_quad(&l, right, up, q)` gives the four world corners of the light's square, in strip order (top left, top right, bottom left, bottom right), with texture coordinates 0 to 1. The two triangles are 0 1 2 and 1 3 2.
7. Move each corner to screen space with the same matrix the rest of the scene uses. Put `sh4der_rise_argb(&l)` in each vertex's colour. Its top byte, the alpha, carries the brightness, so the additive draw fades with it.
8. Before sending, test each triangle with `sh4der_tri_area_ok` (its points in view space), and check the polygon header with `sh4der_poly_hdr_ok`. Send the four vertices as a strip, with the last one marked as the end of the strip.
9. Once a frame, call `sh4der_rise_done(&p, N, t)`. It returns 1 when every light has arrived. Call it once a frame, not once per light.

### At exit

Nothing to free: the effect allocates nothing and keeps no state. Free your texture as you normally do.

### Code sketch

```c
#include <kos.h>
#include "sh4der_rise.h"

#define LIGHTS 48u

static sh4der_rise_params_t rp;
static float src[LIGHTS][3];        /* where each light starts, in world units: fill from your level */
static pvr_poly_hdr_t hdr_glow;     /* built once: additive, dot texture */

/* Your own transform: a world point to a screen vertex (x, y, z after the divide by w). */
void to_screen(const sh4der_rise_vtx_t *world, pvr_vertex_t *out);

void rise_load(void) {              /* after pvr_init and the dot texture is in video memory */
    sh4der_rise_init(&rp);
    rp.stagger = 0.05f;
    rp.jitter = 1.0f;
    rp.seed = 3u;
    /* fill src[][] and build hdr_glow */
}

/* Inside the translucent list, after the world. t: seconds since the effect began.
   right, up: the camera's unit axes in world space. */
void rise_draw(float t, const float right[3], const float up[3]) {
    sh4der_rise_light_t l;
    sh4der_rise_vtx_t q[4];
    pvr_vertex_t v[4];
    unsigned i, k;

    pvr_prim(&hdr_glow, sizeof hdr_glow);
    for (i = 0; i < LIGHTS; i++) {
        if (!sh4der_rise_light(&rp, i, src[i], t, &l) || !sh4der_rise_quad(&l, right, up, q))
            continue;
        for (k = 0; k < 4u; k++) {
            to_screen(&q[k], &v[k]);
            v[k].flags = k == 3u ? PVR_CMD_VERTEX_EOL : PVR_CMD_VERTEX;
            v[k].u = q[k].u;
            v[k].v = q[k].v;
            v[k].argb = sh4der_rise_argb(&l);
            v[k].oargb = 0;
        }
        /* the triangle checks of step 8 go here, then: */
        pvr_prim(v, sizeof v);
    }
}
```

Once a frame, `sh4der_rise_done(&rp, LIGHTS, t)` tells you when the whole effect is at rest, if you want to stop animating it.

### Settings that matter

These are the fields of `sh4der_rise_params_t`, set by `sh4der_rise_init` (values from README "The rise effect" and the header). Each is a plain field, not a macro, except the last row.

| Setting | Default | What it does |
|---|---|---|
| `stagger` | 0.4 s | Time between one light's lift-off and the next, in index order. Must be 0 or more. |
| `jitter` | 3.0 s | Extra hashed delay per light. Larger than `stagger` shuffles the order. Equal to it or smaller keeps the order. |
| `rise_time` | 6.0 s | Time from lift-off to arrival. Must be above 0. |
| `sky_y` | 60 | Height where the stars rest (the bottom of the band), in world units. |
| `sky_band` | 20 | Height of the band above `sky_y`. Each star takes a hashed height inside it. |
| `sky_spread` | 40 | Largest sideways distance a star lands from its source, in world units. |
| `sway_amp` | 1.5 | Sideways drift while rising, in world units. |
| `sway_freq` | 0.3 | Sway swings per second. |
| `size0` | 2.0 | Side of the square while sitting, in world units. Must be above 0. |
| `size1` | 0.5 | Side of the square as a star, in world units. Must be above 0. |
| `col0` | (255, 176, 96) | Start colour, warm. Stored as 0 to 1 per channel. |
| `col1` | (220, 230, 255) | End colour, cool white. Stored as 0 to 1 per channel. |
| `bright0` | 1.0 | Start brightness, 0 to 1. |
| `bright1` | 0.8 | Star brightness, 0 to 1. |
| `twinkle_depth` | 0.3 | Share, 0 to 1, of the star brightness the twinkle can take away. |
| `twinkle_rate` | 0.7 | Twinkle flickers per second. |
| `seed` | 0 | Mixed into every hash. A new seed gives a new sky. |
| `SH4DER_RISE_TWINKLE_IN` | 1.0 s | Macro: time for the twinkle to fade in after arrival. |

## Pitfalls

- **Bad settings give nothing, and no error.** `sh4der_rise_light` and `sh4der_rise_done` return 0 when a field is out of range (a `rise_time` of 0, a colour above 1, a `size0` of 0). Nothing is drawn. While you are still testing, call `sh4der_rise_valid(&p)` after you set the fields.
- **Keep the light count and the indices fixed.** A light's lift-off time, sky spot and sway all come from its index and the seed. Putting a new light in the middle of the array moves every light after it to a new place.
- **Pass the same clock.** Time is the caller's. A paused clock, or one you move back and forth by hand, shows the same frame for the same time, which is the point. A negative time shows every light sitting.
- **Lights go up only when `sky_y` is above the sources.** Otherwise they sink.
- **Do not call `sh4der_rise_done` once per light.** It loops over all `n` lights each time.
- **Many translucent squares in one small patch of the screen share the same tiles.** The PVR (the Dreamcast's graphics chip) sorts each triangle into 32 x 32 pixel tiles, so squares piled into one tile all pass through it. Spread the lights, or send fewer in one place.
- **Check each triangle and header before you send.** A triangle with no area on the screen must not be sent, because the PVR draws it as a stray line of pixels. A polygon header (the short record that tells the PVR how to draw the triangles after it) that was never compiled in step 3 is all zeros. The PVR reads zero as the end of the list, so that header must not be sent either. Test both in step 8, with `sh4der_tri_area_ok` and `sh4der_poly_hdr_ok`.
- **The shape is a square.** `sh4der_rise_quad` gives a camera-facing square only, and you draw it. For a round glow, use a soft dot texture on it.

## Related

- [Sparks and tracers [spark]](spark.md): a pool of camera-facing squares, which a rising light can use instead of its own quads (the Match Light demo, a two-minute short film of a snowy night street in which a girl strikes matches and, in one shot, the candles on a small tree rise, `demo/matchlight/matchlight.c`, sends its lights that way).
- [Drifting specks [motes]](motes.md): the same stateless idea for a steady field of specks.
- [Recommended limits](../limits/recommended-limits.md).
- [What do you want to make?](../start-here/what-do-you-want.md).
