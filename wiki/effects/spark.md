---
title: "Sparks and tracers [spark]: a pool of short bright quads, and how to add one"
tags: [effect, spark, particles]
updated: 2026-12-06
sources: [include/sh4der_spark.h, src/sh4der_spark.c, test/spark_test.c, demo/matchlight/matchlight.c, README.md "The spark effect", README.md "Spark tuning", 'AGENTS.md "Call order: spark"']
---
# Sparks and tracers [spark]: a pool of short bright quads, and how to add one

![the glow round a lit match](../images/spark.png)

**What you will learn:** what the spark pool holds, the three things you can spawn (a billboard, a streak and a burst), how to keep a flash or a tracer from being pushed out, and the calls, in order, to draw them.
**For:** a programmer who wants muzzle flashes, tracers, impact sparks, a welding light, fireflies, or any few dozen short bright things at once.

> **In plain words.** A small pool of 24 short-lived flat shapes that always turn to face the camera: a flash at a gun's muzzle, a thin line of light that flies to a wall, a shower of sparks. Each one starts bright and fades over its life. Light adds to light, so overlapping sparks look brighter, and the order you draw them in does not matter. When the pool is full, a plain spark makes way for a new one. A flash or a tracer that is marked to keep, though, is never thrown out to make room for a spark. Words you may not know are in the [glossary](../glossary.md).

## Try this first

Start with these. Each name is the header's macro, and the number after it is its default.

1. `SH4DER_SPARK_MAX` 24: the pool holds 24 quads, so at most 96 vertices are sent a frame.
2. `SH4DER_SPARK_MIN_PX` 0.8: the thinnest a streak may draw, in pixels on screen. A far tracer stays a line and does not flicker.
3. `SH4DER_SPARK_INSET` 0.0078125: keeps the texture reads inside each cell's edge. That is half a texel (one dot of the texture) of a 64-texel atlas. For another size, use 0.5 divided by the atlas's side.
4. Mark a flash and a tracer `SH4DER_SPARK_KEEP`. Leave plain sparks unmarked.
5. A shot, as the README lays it out: a `KEEP` billboard at the muzzle for 2 frames, a `KEEP | RETREAT | TAIL0` streak from the muzzle to the hit for 4 frames, and, at the hit, a billboard plus a burst along the reflected shot. A life is counted in seconds, so 2 frames at 60 frames a second is 2 / 60 of a second.

Header: [sh4der_spark.h](../../include/sh4der_spark.h). Source: [sh4der_spark.c](../../src/sh4der_spark.c). Guide: [Light and glow](../start-here/genre-light-and-glow.md).

## What it does

The pool is a fixed array of 24 short-lived quads. A quad is a flat shape with four corners. Each quad is one of two shapes.

- **Billboard.** A square that always faces the camera. You give it a centre, a half size (half of its width) and a spin, which turns it about the line of sight. Use it for a flash, a glint, a spark dot or a glow.
- **Streak.** A thin strip that runs from a tail to a head, with a width across. It turns to face the camera, and its width never falls below the pixel floor (`SH4DER_SPARK_MIN_PX`). Three flags change how it behaves:
  - `SH4DER_SPARK_RETREAT`: the tail moves up to the head over the life, so a tracer is swallowed by its hit.
  - `SH4DER_SPARK_TAIL0`: the tail's vertices are black, so the streak fades along its length with no hard end.
  - `SH4DER_SPARK_GRAVITY`: each update adds gravity to the quad's velocity.

**Brightness.** The colour is multiplied by (1 minus age over life) and sent as the vertex colour. The blend is ONE / ONE, which adds the colour to what is already on screen, with no alpha. So a dying quad only adds less. Give the colour at birth already scaled to the strength you want.

**The pool rule.** A quad made with the `KEEP` flag (`SH4DER_SPARK_KEEP`) is a KEEP quad, and every other quad is a plain quad. Nearest its end means the quad that has used up the largest share of its life. A new quad takes the place of the plain quad nearest its end. Only when no plain quad is left does a new KEEP quad take the place of the KEEP quad nearest its end. A new plain quad is dropped, and counted in `pool.dropped`, when every slot holds a KEEP quad. So sparks die first, and a flash or a tracer is never lost to a spark.

**The atlas.** One texture cut into equal cells, a set number across and a set number down. A quad names the cell it uses. A billboard shows the whole cell. A streak stretches the texture along its length, from tail to head, and across its width. The atlas needs no alpha: black adds nothing.

**The draw.** `sh4der_spark_draw` sends one [polygon header](../glossary.md) (the short record that tells the PVR, the Dreamcast's graphics chip, how to draw the triangles after it), then four vertices for each live quad that is sent. A quad is sent only when both of its triangles cover some area on screen, so a streak seen end on is dropped. A draw with an empty pool, or with a polygon header that was never compiled, sends nothing.

**Lives.** A life must be more than 0 and no more than `SH4DER_SPARK_LIFE_MAX` (60 seconds). If the update runs once a frame, a spark with a life of n frames is drawn n times.

## When to use it

- A few dozen short bright things at once: flashes, tracers, impact sparks, a welding torch, a sparkler, fireflies.
- Not for a field of rain, snow or falling sparks over an area. Use the [emitter](emit.md) on the [effect world](fxbase.md). The emitter's textured mode draws its streaks with this same quad.
- A lamp's glow on the ground: use a [light pool](pool.md), with a halo quad taken from this pool.

## How to add it

What you need: SH4ZAM linked (a separate maths library, by another author, that this library depends on), `include/` on the include path, and a texture atlas you make yourself. The atlas is cells of one picture, with no alpha, loaded into video memory in the format you choose.

### At load

1. Load the atlas into video memory, in the format you pass to `sh4der_spark_init`.
2. Call `sh4der_spark_init(texture, width, height, txr_format)` once. Call it again if the texture moves to a new place. It returns 0 for a NULL texture, and then nothing is drawn.
3. Call `sh4der_spark_reset(&pool)` before the first spawn. It empties the pool.

### On each event

4. Spawn what the event needs:
   - `sh4der_spark_billboard(&pool, centre, half, spin, argb, life, cell, flags)` for a square.
   - `sh4der_spark_streak(&pool, tail, head, vel, width, argb, life, cell, flags)` for a line. `vel` may be NULL, and then the streak stays put.
   - `sh4der_spark_burst(&pool, at, reflected, n, cone, speed, len_min, len_max, width, argb, life, cell)` for a fan of streaks that fall with gravity, all from one point. `reflected` is the unit direction of the shot after it bounces off the surface.
   - A spawn returns 0 when it is dropped. `pool.dropped` counts the refusals.

### Once a game step

5. Call `sh4der_spark_update(&pool, dt, gravity)`. Pass NULL for no gravity. `dt` is the time since the last update, in seconds. A `dt` above 1 second is cut to 1 second, and a `dt` of 0 or less changes nothing.

### Inside the translucent list, after the world

6. Fill a `sh4der_spark_view_t`. It holds the camera's unit axes `right`, `up` and `fwd` in world space, the eye position, `near_z` (the near plane), `focal_px` (the focal length, in pixels of screen x for x / z = 1), `min_px` (the thinnest a streak may draw), `inset` (how far in from each cell's edge the texture read stays), and the atlas's `cols` and `rows`. If you use the [effect world](fxbase.md), `sh4der_fx_spark_view` fills the axes, the eye, the near plane, the focal length and `min_px` for you. Then set `inset` and the atlas's `cols` and `rows` yourself. The helper sets `inset` to 0 and `cols` and `rows` to 1.
7. Fill a `sh4der_spark_screen_t` with `sh4der_spark_screen_make(cx, cy, focal_y_px)`. That gives the plain depth value, 1 / z. If your world uses a different depth value, set `z_base` and `z_scale` yourself to match it.
8. Call `sh4der_spark_draw(&pool, &view, &screen)`. It returns the number of quads sent.

### Your own vertex path

`sh4der_spark_quad` gives the four corners of one quad in view space, in strip order 0 1 2 3. The two triangles are (0 1 2) and (1 2 3). If you send them yourself, project them, and test each triangle with `sh4der_tri_area_ok` first. Otherwise a streak seen end on becomes a sliver.

### Code sketch

The sizes, colours, cells and the near plane below are the caller's own table. The numbers are placeholders.

```c
#include <kos.h>
#include "sh4der_spark.h"

static sh4der_spark_pool_t pool;           /* reset before the first spawn */
static sh4der_spark_view_t view;
static sh4der_spark_screen_t screen;

void sparks_init(void *atlas) {            /* at load, after pvr_init; atlas: 64 x 64, 2 x 2 cells */
    sh4der_spark_init(atlas, 64, 64, PVR_TXRFMT_RGB565 | PVR_TXRFMT_TWIDDLED);
    sh4der_spark_reset(&pool);
}

/* On a shot. muzzle, hit: world positions. reflected: unit direction of the shot after the bounce. */
void spark_shot(const float muzzle[3], const float hit[3], const float reflected[3]) {
    const uint32_t warm = 0x00FFC878u;     /* colour at birth; the alpha byte is not used */

    sh4der_spark_billboard(&pool, muzzle, FLASH_HALF, 0.0f, warm, 2.0f / 60.0f, 0u, SH4DER_SPARK_KEEP);
    sh4der_spark_streak(&pool, muzzle, hit, NULL, TRACER_WIDTH, warm, 4.0f / 60.0f, 1u,
                        SH4DER_SPARK_KEEP | SH4DER_SPARK_RETREAT | SH4DER_SPARK_TAIL0);
    sh4der_spark_burst(&pool, hit, reflected, SPARK_COUNT, SPARK_CONE, SPARK_SPEED,
                       SPARK_LEN_MIN, SPARK_LEN_MAX, SPARK_WIDTH, warm, 0.4f, 2u);
}

void sparks_step(float dt) {               /* once a game step */
    static const float gravity[3] = { 0.0f, -9.8f, 0.0f };   /* your world's units */
    sh4der_spark_update(&pool, dt, gravity);
}

/* Inside the translucent list, after the world. right, up, fwd, eye: the camera in world space. */
void sparks_draw(const float right[3], const float up[3], const float fwd[3], const float eye[3],
                 float focal_px, float cx, float cy) {
    unsigned k;

    for (k = 0; k < 3; k++) {
        view.right[k] = right[k]; view.up[k] = up[k]; view.fwd[k] = fwd[k]; view.eye[k] = eye[k];
    }
    view.near_z = NEAR_Z;
    view.focal_px = focal_px;
    view.min_px = SH4DER_SPARK_MIN_PX;
    view.inset = SH4DER_SPARK_INSET;       /* half a texel of a 64-texel atlas */
    view.cols = 2u;
    view.rows = 2u;
    screen = sh4der_spark_screen_make(cx, cy, focal_px);
    sh4der_spark_draw(&pool, &view, &screen);
}
```

## Settings that matter

From README "Spark tuning". Change them in your build or your own table, not in the header.

| Macro | Default | What it does |
|---|---|---|
| `SH4DER_SPARK_MAX` | 24 | Quads the pool holds. Each live quad sends four vertices, so 96 at most a frame. |
| `SH4DER_SPARK_MIN_PX` | 0.8 | Least width of a streak on screen, in pixels. |
| `SH4DER_SPARK_INSET` | 0.0078125 | How far in from each cell's edge the texture read stays, in texture units. This is half a texel of a 64-texel atlas. |
| `SH4DER_SPARK_LIFE_MAX` | 60.0 | Longest life, in seconds. The age is stored as a 16-bit count of milliseconds. |

Memory: the pool is 1,256 bytes (24 quads of 52 bytes, then 8 bytes), and your program holds it. The draw keeps one 32-byte polygon header. The atlas is yours too: a 64 x 64 atlas in VQ-compressed RGB565 (a compressed texture format) takes about 3 KB of video memory.

## Pitfalls

- **Draw inside the translucent list, after the world.** Drawn before the world, the sparks are hidden behind it. A draw never opens or closes a list and never waits.
- **Reset the pool before the first spawn.** A pool that was never zeroed or reset has slots full of junk values.
- **Set both depth fields of the screen record, or use `sh4der_spark_screen_make`.** An unset field holds junk. A `z_scale` of 0 or less is read as 1.
- **The atlas has no alpha.** Black adds nothing, so anything you want to show must be bright.
- **A life of 0, or more than `SH4DER_SPARK_LIFE_MAX`, is refused.** So is a billboard with a half size of 0 or less. The spawn returns 0.
- **A full pool of `KEEP` quads drops plain sparks.** Read `pool.dropped` if sparks go missing.
- **A texture that moved needs `sh4der_spark_init` again.** The header keeps the texture's address.
- **Your own vertex path must test both triangles.** Use `sh4der_tri_area_ok` on each, as the draw does.

## Related

- [Lightning [bolt]](bolt.md): the same view and screen records.
- [Drifting specks [motes]](motes.md): the same screen record, for small textured specks.
- [Emitter [emit]](emit.md): rain, snow and falling sparks as a field. Its textured mode draws with this quad.
- [Light pools [pool]](pool.md): a lamp's glow on the ground, with a halo quad.
- [Send checks [guard]](guard.md): the area test the draw uses.
- [Light and glow](../start-here/genre-light-and-glow.md): the genre guide.
