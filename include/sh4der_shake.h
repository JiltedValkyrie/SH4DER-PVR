/*
   ███████╗██╗  ██╗ █████╗ ██╗  ██╗███████╗
   ██╔════╝██║  ██║██╔══██╗██║ ██╔╝██╔════╝
   ███████╗███████║███████║█████╔╝ █████╗
   ╚════██║██╔══██║██╔══██║██╔═██╗ ██╔══╝
   ███████║██║  ██║██║  ██║██║  ██╗███████╗
   ╚══════╝╚═╝  ╚═╝╚═╝  ╚═╝╚═╝  ╚═╝╚══════╝

   SH4DER-PVR: shake (camera shake from an impact, as a function of time)

   sh4der_shake.h
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.
   Needs: SH4ZAM

   STATIC LIGHT: not used here.

   RECOMMENDED (wiki/limits/header-recommended.md)
   Start with: sh4der_shake_init's values; strength 1 for a rocket, about 0.02 for a bullet (below `cutoff` it is nothing)
   Do:        call it each frame for each live impact with that impact's age and the camera's distance from it, add the
               offsets (sh4der_shake_add) and move your own camera by the sum, in the camera's own axes
   Do not:     keep the result between frames as state; feed it a distance in any unit but metres; shake the HUD with it
   See:        wiki/effects/shake.md (settings, human guide), README.md "The shake effect"

   Settings and measurements live in the wiki; this header says what the thing is and how to call it.
*/

/** \file    sh4der_shake.h
    \brief   Camera shake as a pure function: given an impact's strength, its age and the camera's distance from it, the
             offset (and a small roll) to apply to the camera. It moves nothing itself and keeps nothing.

    The shake is two sines a axis at frequencies that do not share a period, so it never repeats while it lasts, with
    phases from an integer hash of `seed` (a different impact shakes differently; the same impact the same way every
    time, so a run can be replayed). Its size is `strength` x a fade by distance (1 at the impact, 0 from `reach`, the
    square of a straight ramp) x a fade by age (1 at age 0, 0 at `time_s`, the square of a straight ramp). A strength
    under `cutoff` gives exactly nothing, so a bullet can be sent through the same call and costs the camera nothing.

    Axes: x right, y up, z forward, in the CAMERA's frame: move the camera's eye by `offset` rotated into the world,
    and roll its up vector by `roll`. The forward part is small (0.4 of the others) so the picture does not breathe.

    Several impacts: call once for each and `sh4der_shake_add` the results.

    A launch kick (`sh4der_shake_kick_at`): one heavy low jolt instead of a buzz, from the age alone: the camera is shoved sideways
    along x (the caller gives the side, -1 .. 1) with a smaller dip, push back and lean, then swings once the other way and settles. The same `sh4der_shake_t` comes out,
    so it adds to an impact's shake.

    Units: metres, seconds, radians.

    No allocation, no globals. SH4ZAM through sh4der_core.h (sine-cosine, reciprocal).

    Version and maturity: wiki/status/maturity.md
    The effect: a camera that jolts and settles after an impact, with no state.
    Typical use: a rocket or explosion near the camera, a heavy landing, a big gun's kick.
    Use it for: any shake that is a function of the clock and the distance.

    \author Jilted Valkyrie

    PVR terms (TA, TR/OP list, EOL, twiddled, direct render): see the PVR glossary in README.md.
*/

#ifndef SH4DER_SHAKE_H
#define SH4DER_SHAKE_H

#include <stdint.h>
#include "sh4der_core.h"
#include "sh4der_motes.h"

#ifdef __cplusplus
extern "C" {
#endif

/** \brief The shake's settings. Filled by sh4der_shake_init, then changed by the caller. */
typedef struct {
    float reach;     /**< \brief Distance from the impact, metres, from which there is no shake (> 0). */
    float time_s;    /**< \brief Seconds the shake lasts (> 0). */
    float freq;      /**< \brief Main frequency, hertz (> 0). */
    float offset;    /**< \brief Largest sideways move at strength 1 and distance 0, metres (>= 0). */
    float roll;      /**< \brief Largest roll at strength 1 and distance 0, radians (>= 0). */
    float cutoff;    /**< \brief A strength under this gives nothing, 0 .. 1. */
} sh4der_shake_params_t;

/** \brief One shake: the camera's offset in its own axes and its roll. */
typedef struct {
    float offset[3];   /**< \brief x right, y up, z forward, metres. */
    float roll;        /**< \brief Radians about the view direction. */
} sh4der_shake_t;

/** \brief The starting values: reach 40 m, 0.8 s, 13 Hz, 0.08 m, 0.03 rad, cutoff 0.05. */
static inline void sh4der_shake_init(sh4der_shake_params_t *p) {
    if (!p) return;
    p->reach = 40.0f; p->time_s = 0.8f; p->freq = 13.0f; p->offset = 0.08f; p->roll = 0.03f; p->cutoff = 0.05f;
}

/** \brief 1 when every field is in range (NaN is out of range). */
static inline int sh4der_shake_ok(const sh4der_shake_params_t *p) {
    return p && p->reach > 0.0f && p->reach < 1.0e5f && p->time_s > 0.0f && p->time_s < 1.0e3f && p->freq > 0.0f && p->freq < 1.0e3f
        && p->offset >= 0.0f && p->offset < 100.0f && p->roll >= 0.0f && p->roll < 3.0f && p->cutoff >= 0.0f && p->cutoff <= 1.0f;
}

/** \brief Zero shake. */
static inline void sh4der_shake_zero(sh4der_shake_t *s) {
    if (!s) return;
    s->offset[0] = 0.0f; s->offset[1] = 0.0f; s->offset[2] = 0.0f; s->roll = 0.0f;
}

/** \brief `sum` += `a`: the shake of two impacts together. */
static inline void sh4der_shake_add(sh4der_shake_t *sum, const sh4der_shake_t *a) {
    if (!sum || !a) return;
    sum->offset[0] += a->offset[0]; sum->offset[1] += a->offset[1]; sum->offset[2] += a->offset[2]; sum->roll += a->roll;
}

/* The sine of an angle in turns (any sign), through SH4ZAM's 16-bit angle form: FSCA in SH4ZAM's own asm, the same instruction
   and the same 1 / 65536 of a turn as shz_sincosf. With -ffast-math shz_sincosf goes through GCC's sin and cos builtins, and
   sh-elf-gcc 15.2 fails in reload (an internal compiler error) where several of them are live in one function, as here. */
static inline float sh4der_shake_sin_(float turns) {
    return shz_sincosu16((uint16_t)(uint32_t)(sh4der_frac_(turns) * 65536.0f)).sin;
}

/* One axis of the shake: two sines, each with a phase from the seed and a slot (sh4der_motes_hash01: stateless), the second at 1.73 times the first and a little less strong, in -1 .. 1. */
static inline float sh4der_shake_axis_(float t, float freq, uint32_t seed, uint32_t axis) {
    const float s1 = sh4der_shake_sin_(freq * t + sh4der_motes_hash01(seed, axis * 2u));
    const float s2 = sh4der_shake_sin_(freq * 1.73f * t + sh4der_motes_hash01(seed, axis * 2u + 1u));

    return sh4der_lerp_(s2, s1, 0.62f);
}

/* sh4der_shake_at's work, set into `out` (add 0) or added to it (add 1). Written straight into the caller's struct: sh-elf-gcc
   15.2 fails in reload (an internal compiler error) with -ffast-math when this is written into a local struct that is then read. */
static inline int sh4der_shake_into_(const sh4der_shake_params_t *p, float strength, float age, float dist, uint32_t seed,
                                     sh4der_shake_t *out, int add) {
    float fd, fa, amp, t;

    if (!out || !sh4der_shake_ok(p) || !(strength >= 0.0f) || !(age >= 0.0f) || !(dist >= 0.0f)
        || !sh4der_finite_(strength) || !sh4der_finite_(age) || !sh4der_finite_(dist)) return 0;
    if (!add) sh4der_shake_zero(out);
    if (strength < p->cutoff || strength <= 0.0f || age >= p->time_s || dist >= p->reach) return 1;
    strength = sh4der_sat_(strength);
    fd = 1.0f - dist * sh4der_recip_pos_(p->reach);
    fa = 1.0f - age * sh4der_recip_pos_(p->time_s);
    amp = strength * fd * fd * fa * fa;
    t = age;
    out->offset[0] += p->offset * amp * sh4der_shake_axis_(t, p->freq, seed, 0u);
    out->offset[1] += p->offset * amp * sh4der_shake_axis_(t, p->freq * 1.31f, seed, 1u);
    out->offset[2] += p->offset * amp * 0.4f * sh4der_shake_axis_(t, p->freq * 0.83f, seed, 2u);
    out->roll += p->roll * amp * sh4der_shake_axis_(t, p->freq * 0.67f, seed, 3u);
    return 1;
}

/** \brief The shake of one impact. `strength` 0 .. 1 (a rocket 1, a bullet about 0.02), `age` seconds since it (>= 0), `dist` the
    camera's distance from it in metres (>= 0), `seed` any number that tells impacts apart. Returns 0 and writes nothing for a bad
    `p`, a null `out`, or an argument that is not a number or is negative. Returns 1 with a zero shake when the impact is too weak,
    too old or too far. Strength over 1 is held at 1. To sum several impacts, use sh4der_shake_add_at on the sum. */
static inline int sh4der_shake_at(const sh4der_shake_params_t *p, float strength, float age, float dist, uint32_t seed, sh4der_shake_t *out) {
    return sh4der_shake_into_(p, strength, age, dist, seed, out, 0);
}

/** \brief sh4der_shake_at's shake added to `sum` (the sum of several impacts): the same arguments and returns; a 0 leaves `sum`
    as it was. */
static inline int sh4der_shake_add_at(const sh4der_shake_params_t *p, float strength, float age, float dist, uint32_t seed, sh4der_shake_t *sum) {
    return sh4der_shake_into_(p, strength, age, dist, seed, sum, 1);
}

/** \brief The settings of a launch kick. Filled by sh4der_shake_kick_init, then changed by the caller. */
typedef struct {
    float push;      /**< \brief Scale of the sideways shove along the camera's x, metres (>= 0); the largest shove is about half of it. */
    float back;      /**< \brief Scale of the small push back along z, metres (>= 0); 0 for none. */
    float down;      /**< \brief Scale of the dip, metres (>= 0). */
    float roll;      /**< \brief Largest lean, radians (>= 0); it leans the way of the shove. */
    float vary;      /**< \brief How much the seed changes the small parts (back, down, roll), 0 .. 1: 0.25 is plus or minus a quarter. */
    float time_s;    /**< \brief Seconds until it is gone (> 0). */
    float freq;      /**< \brief The swing back's frequency, hertz (> 0). 3 gives one and a half cycles in half a second. */
    float rise_s;    /**< \brief Seconds the shove takes to rise to full (> 0), eased out. */
    float decay;     /**< \brief Decay rate of the swing, 1 / seconds (>= 0). */
} sh4der_shake_kick_params_t;

/** \brief The starting values: push 0.4 m, back 0.04 m, down 0.1 m, roll 0.03 rad, vary 0.25, 0.5 s, 3 Hz, rise 0.06 s, decay 5. */
static inline void sh4der_shake_kick_init(sh4der_shake_kick_params_t *p) {
    if (!p) return;
    p->push = 0.4f; p->back = 0.04f; p->down = 0.1f; p->roll = 0.03f; p->vary = 0.25f;
    p->time_s = 0.5f; p->freq = 3.0f; p->rise_s = 0.06f; p->decay = 5.0f;
}

/** \brief 1 when every field is in range (NaN is out of range). */
static inline int sh4der_shake_kick_ok(const sh4der_shake_kick_params_t *p) {
    return p && p->push >= 0.0f && p->push < 100.0f && p->back >= 0.0f && p->back < 100.0f && p->down >= 0.0f && p->down < 100.0f
        && p->roll >= 0.0f && p->roll < 3.0f && p->vary >= 0.0f && p->vary <= 1.0f && p->time_s > 0.0f && p->time_s < 1.0e3f
        && p->freq > 0.0f && p->freq < 1.0e3f && p->rise_s > 0.0f && p->rise_s < 1.0e3f && p->decay >= 0.0f && p->decay < 1.0e3f;
}

/** \brief One heavy jolt, such as a big gun's kick or a launch, as a pure function of its age. `strength` 0 .. 1 (over 1 is held at 1).
    `side` is a float, held to -1 .. 1: its sign is the way of the main shove along the camera's x (+1 to the right, -1 to the left), its
    size how much of it (0 gives no shove and no lean: only the dip and the small push back). `age` seconds since it (>= 0). `seed`
    is any number that tells shots apart; it changes only the small parts (back, down, roll) by up to `vary`.
    Writes the camera's offset in its own axes (the shove on x, a dip on y, a small push back on z) and a small roll that leans the
    way of the shove: the shove rises fast, then one low swing the other way under a fast fade. Add it to an impact's shake with
    `sh4der_shake_add`. Returns 0 and writes nothing for a bad `p`, a null `out`, or `strength`, `side` or `age` not a number (`strength`
    and `age` also not negative). Returns 1 with a zero shake when `age` has reached `time_s` or `strength` is 0. */
static inline int sh4der_shake_kick_at(const sh4der_shake_kick_params_t *p, float strength, float side, float age, uint32_t seed, sh4der_shake_t *out) {
    float s, c, x, r, shape, amp, v0, v1;

    if (!out || !sh4der_shake_kick_ok(p) || !(strength >= 0.0f) || !(age >= 0.0f)
        || !sh4der_finite_(strength) || !sh4der_finite_(side) || !sh4der_finite_(age)) return 0;
    sh4der_shake_zero(out);
    if (strength <= 0.0f || age >= p->time_s) return 1;
    strength = sh4der_sat_(strength);
    side = sh4der_clamp_(side, -1.0f, 1.0f);
    x = 1.0f - age * sh4der_recip_pos_(p->time_s);
    sh4der_sincos_(SHZ_F_TAU * p->freq * age, &s, &c);
    (void)s;
    /* the shove: a fast rise, the swing (a cosine: out first, then back past rest), the fade, and the ramp to nothing at time_s */
    r = sh4der_sat_(age * sh4der_recip_pos_(p->rise_s));
    shape = c * r * (2.0f - r) * sh4der_exp_(-p->decay * age) * x * x;
    amp = strength * shape;
    v0 = 1.0f + p->vary * (2.0f * sh4der_motes_hash01(seed, 0u) - 1.0f);
    v1 = 1.0f + p->vary * (2.0f * sh4der_motes_hash01(seed, 1u) - 1.0f);
    out->offset[0] = p->push * amp * side;
    out->offset[1] = -p->down * amp * v0;
    out->offset[2] = -p->back * amp * v1;
    out->roll = p->roll * amp * side * v0;
    return 1;
}

#ifdef __cplusplus
}
#endif

#endif /* SH4DER_SHAKE_H */
