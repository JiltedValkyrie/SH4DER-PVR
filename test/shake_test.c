/* SH4DER-PVR: shake test

   test/shake_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.

   Host check of include/sh4der_shake.h: the defaults; bad arguments write nothing; the same arguments give the same shake
   (no state) and a different seed a different one; nothing outside the reach, past the time or under the cutoff; the size
   never passes offset x strength on an axis (and roll likewise) and falls with distance and with age; a rocket against a bullet at the
   same place; two impacts add; every number stays finite over a sweep.
*/

#include <stdio.h>
#include "../include/sh4der_shake.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static float mag(const sh4der_shake_t *s) {
    return sh4der_sqrt_(s->offset[0] * s->offset[0] + s->offset[1] * s->offset[1] + s->offset[2] * s->offset[2]);
}

/* the largest magnitude over a window of a second's start, sampled finely */
static float peak(const sh4der_shake_params_t *p, float strength, float age0, float age1, float dist, uint32_t seed) {
    float a, best = 0.0f;

    for (a = age0; a < age1; a += 1.0f / 600.0f) {
        sh4der_shake_t s;
        float m;

        if (!sh4der_shake_at(p, strength, a, dist, seed, &s)) return -1.0f;
        m = mag(&s);
        if (m > best) best = m;
    }
    return best;
}

static void defaults(void) {
    sh4der_shake_params_t p;
    sh4der_shake_t s = { { 7, 7, 7 }, 7 };

    sh4der_shake_init(&p);
    CHECK(sh4der_shake_ok(&p));
    CHECK(p.reach == 40.0f && p.time_s == 0.8f && p.freq == 13.0f && p.offset == 0.08f && p.roll == 0.03f && p.cutoff == 0.05f);
    sh4der_shake_init(0);
    CHECK(!sh4der_shake_at(0, 1.0f, 0.1f, 5.0f, 1u, &s));
    CHECK(!sh4der_shake_at(&p, 1.0f, 0.1f, 5.0f, 1u, 0));
    CHECK(!sh4der_shake_at(&p, -0.1f, 0.1f, 5.0f, 1u, &s));
    CHECK(!sh4der_shake_at(&p, 1.0f, -0.1f, 5.0f, 1u, &s));
    CHECK(!sh4der_shake_at(&p, 1.0f, 0.1f, -5.0f, 1u, &s));
    CHECK(!sh4der_shake_at(&p, NAN, 0.1f, 5.0f, 1u, &s));
    CHECK(!sh4der_shake_at(&p, 1.0f, INFINITY, 5.0f, 1u, &s));
    CHECK(!sh4der_shake_at(&p, 1.0f, 0.1f, NAN, 1u, &s));
    CHECK(s.offset[0] == 7.0f && s.roll == 7.0f);                       /* a refused call writes nothing */
    p.reach = 0.0f;   CHECK(!sh4der_shake_ok(&p)); p.reach = 40.0f;
    p.time_s = -1.0f; CHECK(!sh4der_shake_ok(&p)); p.time_s = 0.8f;
    p.cutoff = 1.5f;  CHECK(!sh4der_shake_ok(&p)); p.cutoff = 0.05f;
    p.offset = NAN;   CHECK(!sh4der_shake_ok(&p));
}

static void behaviour(void) {
    sh4der_shake_params_t p;
    sh4der_shake_t a, b, z;
    float age, d, roll_max = 0.0f;

    sh4der_shake_init(&p);
    sh4der_shake_zero(&z);

    /* no state; the seed changes it */
    CHECK(sh4der_shake_at(&p, 1.0f, 0.1f, 5.0f, 3u, &a) && sh4der_shake_at(&p, 1.0f, 0.1f, 5.0f, 3u, &b));
    CHECK(a.offset[0] == b.offset[0] && a.offset[1] == b.offset[1] && a.roll == b.roll);
    CHECK(sh4der_shake_at(&p, 1.0f, 0.1f, 5.0f, 4u, &b));
    CHECK(a.offset[0] != b.offset[0] || a.offset[1] != b.offset[1]);

    /* nothing: too far, too old, too weak, strength 0 */
    CHECK(sh4der_shake_at(&p, 1.0f, 0.1f, p.reach, 3u, &a) && mag(&a) == 0.0f && a.roll == 0.0f);
    CHECK(sh4der_shake_at(&p, 1.0f, 0.1f, p.reach + 50.0f, 3u, &a) && mag(&a) == 0.0f);
    CHECK(sh4der_shake_at(&p, 1.0f, p.time_s, 5.0f, 3u, &a) && mag(&a) == 0.0f);
    CHECK(sh4der_shake_at(&p, 1.0f, p.time_s + 3.0f, 5.0f, 3u, &a) && mag(&a) == 0.0f);
    CHECK(sh4der_shake_at(&p, 0.04f, 0.1f, 1.0f, 3u, &a) && mag(&a) == 0.0f && a.roll == 0.0f);   /* a bullet */
    CHECK(sh4der_shake_at(&p, 0.0f, 0.1f, 1.0f, 3u, &a) && mag(&a) == 0.0f);

    /* never over the settings; a rocket at 3 m moves the camera; strength over 1 is held at 1 */
    {
        float axis_max = 0.0f, t;
        uint32_t seed;

        for (seed = 1u; seed <= 8u; seed++)
            for (t = 0.0f; t < p.time_s; t += 1.0f / 600.0f)
                if (sh4der_shake_at(&p, 1.0f, t, 0.0f, seed, &a)) {
                    axis_max = shz_fmaxf(axis_max, shz_fmaxf(sh4der_abs_(a.offset[0]), shz_fmaxf(sh4der_abs_(a.offset[1]), sh4der_abs_(a.offset[2]))));
                }
        CHECK(axis_max > 0.0f && axis_max <= p.offset * 1.001f);   /* each axis stays under the setting */
    }
    CHECK(peak(&p, 1.0f, 0.0f, p.time_s, 3.0f, 9u) > 0.3f * p.offset);
    CHECK(peak(&p, 5.0f, 0.0f, p.time_s, 3.0f, 9u) == peak(&p, 1.0f, 0.0f, p.time_s, 3.0f, 9u));
    for (age = 0.0f; age < p.time_s; age += 1.0f / 600.0f)
        if (sh4der_shake_at(&p, 1.0f, age, 0.0f, 9u, &a) && sh4der_abs_(a.roll) > roll_max) roll_max = sh4der_abs_(a.roll);
    CHECK(roll_max > 0.0f && roll_max <= p.roll * 1.001f);

    /* falls with distance and with age (peaks over windows) */
    CHECK(peak(&p, 1.0f, 0.0f, 0.4f, 5.0f, 9u) > peak(&p, 1.0f, 0.0f, 0.4f, 20.0f, 9u));
    CHECK(peak(&p, 1.0f, 0.0f, 0.4f, 20.0f, 9u) > peak(&p, 1.0f, 0.0f, 0.4f, 35.0f, 9u));
    CHECK(peak(&p, 1.0f, 0.0f, 0.3f, 5.0f, 9u) > peak(&p, 1.0f, 0.4f, 0.7f, 5.0f, 9u));
    CHECK(peak(&p, 1.0f, 0.4f, 0.7f, 5.0f, 9u) > peak(&p, 1.0f, 0.7f, 0.8f, 5.0f, 9u));

    /* a rocket against a bullet at the same place and time */
    CHECK(peak(&p, 1.0f, 0.0f, 0.5f, 10.0f, 2u) > 20.0f * (peak(&p, 0.02f, 0.0f, 0.5f, 10.0f, 2u) + 1e-9f));

    /* two impacts add */
    {
        sh4der_shake_t s1, s2, sum;

        CHECK(sh4der_shake_at(&p, 1.0f, 0.1f, 6.0f, 1u, &s1) && sh4der_shake_at(&p, 0.6f, 0.2f, 12.0f, 2u, &s2));
        sum = s1;
        sh4der_shake_add(&sum, &s2);
        CHECK(sh4der_abs_(sum.offset[0] - (s1.offset[0] + s2.offset[0])) < 1e-9f && sh4der_abs_(sum.roll - (s1.roll + s2.roll)) < 1e-9f);
        sh4der_shake_add(0, &s2);
        sh4der_shake_add(&sum, 0);
    }

    /* a sweep: finite everywhere, including at the edges */
    for (d = 0.0f; d <= p.reach; d += 0.5f)
        for (age = 0.0f; age <= p.time_s; age += 0.02f) {
            CHECK(sh4der_shake_at(&p, 0.7f, age, d, (uint32_t)(d * 7.0f), &a));
            CHECK(sh4der_finite_(a.offset[0]) && sh4der_finite_(a.offset[1]) && sh4der_finite_(a.offset[2]) && sh4der_finite_(a.roll));
        }
}

static void kick(void) {
    sh4der_shake_kick_params_t p;
    sh4der_shake_t a, b, s = { { 7, 7, 7 }, 7 };
    float t, xpeak = 0.0f, tpeak = 0.0f, prev = 0.0f, late = 0.0f;
    int changes = 0, seed;

    sh4der_shake_kick_init(&p);
    CHECK(sh4der_shake_kick_ok(&p));
    CHECK(p.push == 0.4f && p.back == 0.04f && p.down == 0.1f && p.roll == 0.03f && p.vary == 0.25f);
    CHECK(p.time_s == 0.5f && p.freq == 3.0f && p.rise_s == 0.06f && p.decay == 5.0f);
    sh4der_shake_kick_init(0);
    CHECK(!sh4der_shake_kick_at(0, 1.0f, 1.0f, 0.1f, 1u, &s));
    CHECK(!sh4der_shake_kick_at(&p, 1.0f, 1.0f, 0.1f, 1u, 0));
    CHECK(!sh4der_shake_kick_at(&p, -0.1f, 1.0f, 0.1f, 1u, &s));
    CHECK(!sh4der_shake_kick_at(&p, 1.0f, 1.0f, -0.1f, 1u, &s));
    CHECK(!sh4der_shake_kick_at(&p, NAN, 1.0f, 0.1f, 1u, &s));
    CHECK(!sh4der_shake_kick_at(&p, 1.0f, NAN, 0.1f, 1u, &s));
    CHECK(!sh4der_shake_kick_at(&p, 1.0f, INFINITY, 0.1f, 1u, &s));
    CHECK(!sh4der_shake_kick_at(&p, 1.0f, 1.0f, INFINITY, 1u, &s));
    CHECK(s.offset[0] == 7.0f && s.roll == 7.0f);
    p.time_s = 0.0f; CHECK(!sh4der_shake_kick_ok(&p)); p.time_s = 0.5f;
    p.rise_s = NAN;  CHECK(!sh4der_shake_kick_ok(&p)); p.rise_s = 0.06f;
    p.decay = -1.0f; CHECK(!sh4der_shake_kick_ok(&p)); p.decay = 5.0f;
    p.vary = 1.5f;   CHECK(!sh4der_shake_kick_ok(&p)); p.vary = 0.25f;

    /* nothing at age 0, nothing at the end or after, nothing at strength 0; no state */
    CHECK(sh4der_shake_kick_at(&p, 1.0f, 1.0f, 0.0f, 5u, &a) && a.offset[0] == 0.0f && a.offset[2] == 0.0f);
    CHECK(sh4der_shake_kick_at(&p, 1.0f, 1.0f, p.time_s, 5u, &a) && a.offset[0] == 0.0f && a.roll == 0.0f);
    CHECK(sh4der_shake_kick_at(&p, 1.0f, 1.0f, 3.0f, 5u, &a) && a.offset[1] == 0.0f && a.offset[2] == 0.0f);
    CHECK(sh4der_shake_kick_at(&p, 0.0f, 1.0f, 0.1f, 5u, &a) && a.offset[0] == 0.0f && a.offset[1] == 0.0f);
    {
        volatile float age = 0.1f;   /* a value the compiler cannot work out at build time: both calls then run the same code */

        CHECK(sh4der_shake_kick_at(&p, 1.0f, 1.0f, age, 5u, &a) && sh4der_shake_kick_at(&p, 1.0f, 1.0f, age, 5u, &b));
        CHECK(a.offset[0] == b.offset[0] && a.offset[1] == b.offset[1]);
    }

    /* the shove: on x, to the right at side 1 first; a quick rise, few sign changes in the first half second, quiet at the end */
    for (t = 0.0f; t < p.time_s; t += 1.0f / 600.0f) {
        CHECK(sh4der_shake_kick_at(&p, 1.0f, 1.0f, t, 5u, &a));
        CHECK(sh4der_finite_(a.offset[0]) && sh4der_finite_(a.offset[1]) && sh4der_finite_(a.offset[2]) && sh4der_finite_(a.roll));
        if (a.offset[0] > xpeak) { xpeak = a.offset[0]; tpeak = t; }
        if (a.offset[0] != 0.0f) {
            if (prev != 0.0f && (prev < 0.0f) != (a.offset[0] < 0.0f)) changes++;
            prev = a.offset[0];
        }
        if (t > 0.45f) late = shz_fmaxf(late, sh4der_abs_(a.offset[0]));
    }
    CHECK(xpeak > 0.3f * p.push && xpeak <= p.push);
    CHECK(tpeak > 0.0f && tpeak < 0.12f);
    CHECK(changes >= 2 && changes <= 3);
    CHECK(late < 0.02f * p.push);
    CHECK(sh4der_shake_kick_at(&p, 1.0f, 1.0f, tpeak, 5u, &a) && a.offset[1] < 0.0f && a.offset[2] < 0.0f && a.roll > 0.0f);
    CHECK(sh4der_abs_(a.offset[2]) < 0.2f * a.offset[0]);        /* the part along z stays small */

    /* the side flips the shove and the lean and nothing else; a half side is half; past 1 is held at 1 */
    CHECK(sh4der_shake_kick_at(&p, 1.0f, -1.0f, tpeak, 5u, &b));
    CHECK(b.offset[0] == -a.offset[0] && b.roll == -a.roll && b.offset[1] == a.offset[1] && b.offset[2] == a.offset[2]);
    CHECK(sh4der_shake_kick_at(&p, 1.0f, 0.5f, tpeak, 5u, &b) && sh4der_abs_(b.offset[0] * 2.0f - a.offset[0]) < 1e-6f);
    CHECK(sh4der_shake_kick_at(&p, 1.0f, 9.0f, tpeak, 5u, &b) && b.offset[0] == a.offset[0] && b.roll == a.roll);
    CHECK(sh4der_shake_kick_at(&p, 1.0f, -9.0f, tpeak, 5u, &b) && b.offset[0] == -a.offset[0]);

    /* side 0: no shove and no lean, only the dip and the small push back */
    CHECK(sh4der_shake_kick_at(&p, 1.0f, 0.0f, tpeak, 5u, &b) && b.offset[0] == 0.0f && b.roll == 0.0f);
    CHECK(b.offset[1] == a.offset[1] && b.offset[2] == a.offset[2] && b.offset[1] < 0.0f);

    /* strength scales it, over 1 is held at 1; the seed changes only the small parts */
    CHECK(sh4der_shake_kick_at(&p, 0.5f, 1.0f, tpeak, 5u, &b) && sh4der_abs_(b.offset[0] * 2.0f - a.offset[0]) < 1e-6f);
    CHECK(sh4der_shake_kick_at(&p, 4.0f, 1.0f, tpeak, 5u, &b) && b.offset[0] == a.offset[0]);
    for (seed = 1; seed < 20; seed++) {
        CHECK(sh4der_shake_kick_at(&p, 1.0f, 1.0f, tpeak, (uint32_t)seed, &b));
        CHECK(b.offset[0] == a.offset[0]);
        CHECK(sh4der_abs_(b.offset[1]) <= sh4der_abs_(a.offset[1]) * 1.6f && sh4der_abs_(b.offset[1]) >= sh4der_abs_(a.offset[1]) * 0.55f);
    }
    CHECK(sh4der_shake_kick_at(&p, 1.0f, 1.0f, tpeak, 6u, &b) && b.offset[1] != a.offset[1]);
    p.back = 0.0f;
    CHECK(sh4der_shake_kick_at(&p, 1.0f, 1.0f, tpeak, 5u, &b) && b.offset[2] == 0.0f && b.offset[0] == a.offset[0]);

    /* it adds to an impact's shake */
    {
        sh4der_shake_params_t sp;
        sh4der_shake_t i, sum;

        sh4der_shake_init(&sp);
        CHECK(sh4der_shake_at(&sp, 1.0f, 0.1f, 6.0f, 1u, &i));
        sum = i;
        sh4der_shake_add(&sum, &a);
        CHECK(sh4der_abs_(sum.offset[0] - (i.offset[0] + a.offset[0])) < 1e-9f);
    }
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    defaults();
    behaviour();
    kick();
    if (fails) { fprintf(stderr, "shake_test: %d FAILED\n", fails); return 1; }
    printf("shake_test: all passed\n");
    return 0;
}
