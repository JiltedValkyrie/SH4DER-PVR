---
title: "Camera shake [shake]: a jolt that fades with time and distance"
tags: [effect, shake, camera, routine]
updated: 2026-12-06
sources: [include/sh4der_shake.h, include/sh4der_impact.h, test/shake_test.c, README.md "The shake effect", AGENTS.md "Files"]
---
# Camera shake [shake]: a jolt that fades with time and distance

**What you will learn:** how an impact near the camera jolts it, how to add the shake to a camera each frame, the launch kick for a heavy gun, the settings, and the mistakes to avoid.
**For:** a programmer who wants the camera to shake after a rocket, an explosion or a heavy landing, and a big gun to kick it, while a bullet does nothing.

> **In plain words.** You tell the function how strong the hit was, how long ago it happened, how far the camera is from it, and a seed: a number that makes this hit shake differently from the others. It tells you how far to nudge the camera and how much to tilt it this frame. A big hit close by shakes hard and settles in under a second. The same hit far away, or a tiny bullet, does nothing. The function remembers nothing, so any moment can be asked for at any time. It moves nothing itself: your camera does the moving.

## Try this first

1. Call `sh4der_shake_init(&p)` once, at load. Its defaults are: `reach` 40 m, `time_s` 0.8 s, `freq` 13 Hz, `offset` 0.08 m, `roll` 0.03 rad and `cutoff` 0.05.
2. Each frame, add up the shake of every live impact. For each one, call `sh4der_shake_add_at(&p, strength, age, distance, seed, &sum)`. A rocket is strength 1. A bullet is about 0.02, which is under the default `cutoff` of 0.05, so it gives nothing.
3. Move the camera by the sum: `offset[0]` along its right, `offset[1]` along its up, and `offset[2]` along its forward, all in metres. Roll its up vector by `roll`. Do not shake the HUD.
4. For one heavy, low jolt (a big gun's kick, a launch), use the launch kick instead: call `sh4der_shake_kick_init(&k)`, then `sh4der_shake_kick_at` each frame (see below).

Header: [sh4der_shake.h](../../include/sh4der_shake.h). The impact effect calls this for every hit: [Bullet and rocket impacts [impact]](impact.md) (its `SH4DER_IMPACT_SHAKE_ROCKET` is 1.0 and `SH4DER_IMPACT_SHAKE_BULLET` is 0.02). The test program is `test/shake_test.c`, run by `make test`. Guides: [Surfaces and materials](../start-here/genre-surfaces-and-materials.md) and [What do you want to make?](../start-here/what-do-you-want.md).

## What it does

The shake is a pure function: the same inputs always give the same answer, and nothing is stored between frames.

- **Each axis** is two sine waves at frequencies that do not line up, so it looks random and never repeats while it lasts. The phases come from a hash of `seed`: the same impact shakes the same way each time, so a run can be replayed.
- **Its size** is the strength, times a fade by distance (full at the impact, nothing from `reach` away), times a fade by age (full at age 0, nothing at `time_s`). Both fades are squared, so the shake dies away smoothly.
- **A strength under `cutoff`** gives exactly nothing.
- **The axes** are the camera's: x right, y up, z forward, in metres. Roll is in radians about the view direction. The forward move is 0.4 of the size of the others, so the picture does not breathe toward and away from you.

The **launch kick** is a different shape. It depends on the age alone. The camera is shoved sideways along its x axis, toward the side you give. It dips a little, is pushed back a little, leans the way of the shove, and swings once the other way before it settles, in about half a second. A different `seed` changes only the small parts: the dip, the push back and the lean.

## When to use it

- An explosion, a rocket or a heavy landing near the camera: call `sh4der_shake_add_at` for each hit.
- A big gun's kick or a launcher's back-blast: one kick per shot. `side` runs from -1 to 1. +1 shoves the camera to the right first, and -1 shoves it to the left. 0 gives no shove and no lean, only the dip and the small push back.
- Not for a bullet. At the default cutoff a bullet's shake is nothing, so leave bullets out of the sum.
- The shake is for the camera only. Keep the physics of the world out of it.

## How to add it

What you need: your camera's eye, its right, up and forward axes in world space, and a list of live impacts. Each impact needs a position, an age, a strength and a seed.

### At load

1. Call `sh4der_shake_init(&p)` on a `sh4der_shake_params_t`. Change its fields if you need a longer reach or a stronger shake.
2. For a kick, call `sh4der_shake_kick_init(&k)` on a `sh4der_shake_kick_params_t`.

### Each frame

3. Zero the sum with `sh4der_shake_zero(&sum)`.
4. For each live impact, call `sh4der_shake_add_at(&p, strength, age, dist, seed, &sum)`. `dist` is the camera's distance from the impact, in metres. The call returns 0 and writes nothing for bad settings or bad arguments: a negative age or distance, or a number that is not a number. It returns 1 when the impact is too weak, too old or too far. Then the sum is unchanged, which is correct.
5. For a kick, `sh4der_shake_kick_at(&k, strength, side, age, seed, &out)` gives one kick. Add it to the sum with `sh4der_shake_add(&sum, &out)`.
6. Move the camera by `sum.offset`, in its own axes, and roll its up vector by `sum.roll`. Rotate the offset into the world first (see Pitfalls). Move the camera only: never the physics or the HUD.

Each frame, call the functions again with the current ages. Do not keep their results between frames.

### Code sketch

```c
#include "sh4der_shake.h"

static sh4der_shake_params_t shake;         /* sh4der_shake_init(&shake) at load */
static sh4der_shake_kick_params_t kick;     /* sh4der_shake_kick_init(&kick) at load */

typedef struct { float pos[3]; float strength, age; uint32_t seed; } hit_t;   /* your own list of impacts */

/* Once a frame: the sum of the shake of every live impact, in the camera's axes. */
void shake_sum(const hit_t *hit, unsigned n, const float eye[3], sh4der_shake_t *sum) {
    unsigned i;

    sh4der_shake_zero(sum);
    for (i = 0; i < n; i++) {
        const float d = shz_vec3_distance(shz_vec3_init(eye[0], eye[1], eye[2]),
                                          shz_vec3_init(hit[i].pos[0], hit[i].pos[1], hit[i].pos[2]));
        (void)sh4der_shake_add_at(&shake, hit[i].strength, hit[i].age, d, hit[i].seed, sum);
    }
}

/* A big gun's kick, added to the same sum. */
void shake_kick(float strength, float side, float age, uint32_t seed, sh4der_shake_t *sum) {
    sh4der_shake_t k;

    if (sh4der_shake_kick_at(&kick, strength, side, age, seed, &k))
        sh4der_shake_add(sum, &k);
}

/* Move the camera by the sum. right, up, fwd: the camera's unit axes in world space. */
void shake_apply(const sh4der_shake_t *s, const float right[3], const float up[3], const float fwd[3],
                 float eye[3], float cam_up[3]) {
    float sn, cs;
    int k;

    for (k = 0; k < 3; k++)
        eye[k] += right[k] * s->offset[0] + up[k] * s->offset[1] + fwd[k] * s->offset[2];
    sh4der_sincos_(s->roll, &sn, &cs);          /* roll the up vector about the view direction */
    for (k = 0; k < 3; k++)
        cam_up[k] = up[k] * cs + right[k] * sn; /* check on screen that the roll turns the right way */
}
```

### Settings that matter

From README "The shake effect" and the header's `sh4der_shake_init` and `sh4der_shake_kick_init`. These are fields of two settings structs, not macros. The first six rows are the shake's fields, and the rest are the launch kick's.

| Field | Default | What it does |
|---|---|---|
| `reach` (shake) | 40 m | Distance from the impact at which there is no shake. Must be above 0. |
| `time_s` (shake) | 0.8 s | How long the shake lasts. Must be above 0. |
| `freq` (shake) | 13 Hz | Main frequency of the shake. Must be above 0. |
| `offset` (shake) | 0.08 m | Largest sideways move at strength 1 and distance 0. |
| `roll` (shake) | 0.03 rad | Largest roll at strength 1 and distance 0. |
| `cutoff` (shake) | 0.05 | A strength under this gives nothing. From 0 to 1. |
| `push` (kick) | 0.4 m | Scale of the sideways shove. The largest shove is about half of it. |
| `back` (kick) | 0.04 m | Scale of the small push back along z. 0 for none. |
| `down` (kick) | 0.1 m | Scale of the dip. |
| `roll` (kick) | 0.03 rad | Largest lean, the way of the shove. |
| `vary` (kick) | 0.25 | How much the seed changes the small parts (back, dip, lean), 0 to 1. |
| `time_s` (kick) | 0.5 s | How long the kick lasts. |
| `freq` (kick) | 3 Hz | Frequency of the swing back. |
| `rise_s` (kick) | 0.06 s | Time for the shove to rise to full. |
| `decay` (kick) | 5 | How fast the swing fades, per second. |

## Pitfalls

- **The offset is in the camera's axes.** `offset[0]` is right, `offset[1]` is up, and `offset[2]` is forward. Rotate it into the world before you add it to the eye. Adding it to the world x, y and z directly is wrong as soon as the camera turns.
- **Distance is in metres.** Give it in metres, the same unit the rest of the world uses for `reach`. Any other unit makes the shake too big or too small.
- **Do not keep the result.** The shake is a pure function of its inputs. Call it again every frame with the current age.
- **A zero return is an error.** `sh4der_shake_at` and `sh4der_shake_add_at` return 0 for bad settings or arguments, and then write nothing. A return of 1 with no shake means the impact is too weak, old or far, which is correct.
- **Give each impact its own seed.** Two impacts with the same seed shake in step. Give each rocket a seed different from the next one's.
- **Keep it small.** The defaults (`offset` 0.08 m and `roll` 0.03 rad, from `sh4der_shake_init`) are small on purpose. Raise them a little at a time, and stop when the picture looks broken rather than shaken.
- **Shake the camera, not the HUD.** Draw the HUD with the camera as it was.
- **Two kinds of add.** `sh4der_shake_add_at` puts one impact into the sum. `sh4der_shake_add` adds one finished shake to the sum: a kick, or another sum.

## Related

- [Bullet and rocket impacts [impact]](impact.md): calls this for every hit, with its own reach.
- [Skateboard run [skate]](skate.md): another effect that is a pure function of the clock.
- [What do you want to make?](../start-here/what-do-you-want.md).
