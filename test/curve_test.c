/* SH4DER-PVR: curved horizon test

   test/curve_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.

   Host check of the curved horizon: the drop against the formula worked out in double precision at points all round
   the eye; nothing lowered nearer than the start; no crease at the start (the drop just past it is tiny); the drop
   grows along every ray; with side 1 the same at the same distance in every direction, with side 0 nothing from the
   distance across the view; the forward direction's length and height do not matter; against a true sphere within
   2 percent at a quarter of the radius; refused inputs set a bend that lowers nothing; apply_n writes only each y; the
   reach is where the line of sight dips least, the horizon's direction dips by that much, and a held point lands on the
   reach along its own direction; a ray against the bent ground lands on its own line, on the bent ground, at the
   flat ground's point nearer than the start, and misses just over the horizon. */

#include <math.h>
#include <stdio.h>
#include "../include/sh4der_curve.h"

#ifndef SH4DER_TEST_TOL
#define SH4DER_TEST_TOL 0.00002f
#endif

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static double want(double ex, double ez, double fx, double fz, double radius, double start, double side, double x, double z) {
    const double l = sqrt(fx * fx + fz * fz), ux = fx / l, uz = fz / l, dx = x - ex, dz = z - ez;
    const double ahead = dx * ux + dz * uz, across = dz * ux - dx * uz, d = sqrt(ahead * ahead + side * across * across);

    return d > start ? (d - start) * (d - start) / (2.0 * radius) : 0.0;
}

static void formula(void) {
    const float eye[3] = { 3.0f, 6.2f, -40.0f }, fwd[3] = { 0.3f, -0.4f, -1.0f };
    const float sides[3] = { 0.0f, 0.5f, 1.0f };
    sh4der_curve_t c;
    unsigned s, i, j;

    for (s = 0; s < 3u; s++) {
        CHECK(sh4der_curve_make(&c, eye, fwd, 300.0f, 15.0f, sides[s]) == 1);
        for (j = 0; j < 41u; j++)
            for (i = 0; i < 41u; i++) {
                const float x = eye[0] - 200.0f + 10.0f * (float)i, z = eye[2] - 200.0f + 10.0f * (float)j;
                const double w = want(eye[0], eye[2], fwd[0], fwd[2], 300.0, 15.0, sides[s], x, z);
                const double got = sh4der_curve_drop(&c, x, z);

                CHECK(fabs(got - w) <= 1.0e-3 * w + 50.0 * SH4DER_TEST_TOL);
            }
    }
}

static void near_and_smooth(void) {
    const float eye[3] = { 0.0f, 5.0f, 0.0f }, fwd[3] = { 0.0f, 0.0f, -1.0f };
    sh4der_curve_t c;
    unsigned a;

    CHECK(sh4der_curve_make(&c, eye, fwd, SH4DER_CURVE_RADIUS, SH4DER_CURVE_START, SH4DER_CURVE_SIDE) == 1);
    CHECK(sh4der_curve_drop(&c, 0.0f, 0.0f) == 0.0f);
    for (a = 0; a < 16u; a++) {
        const float t = (float)a * 0.392699f, sx = sinf(t), cz = -cosf(t);
        float last = 0.0f, d;

        CHECK(sh4der_curve_drop(&c, 19.9f * sx, 19.9f * cz) == 0.0f);   /* nearer than the start: flat */
        CHECK(sh4der_curve_drop(&c, 20.1f * sx, 20.1f * cz) < 1.0e-4f); /* just past it: no crease */
        for (d = 20.0f; d < 300.0f; d += 5.0f) {                       /* falls further along every ray */
            const float k = sh4der_curve_drop(&c, d * sx, d * cz);

            CHECK(k >= last);
            last = k;
        }
    }
}

static void sides_and_forward(void) {
    const float eye[3] = { 10.0f, 4.0f, 20.0f }, fwd[3] = { 0.0f, 0.0f, -1.0f };
    const float tall[3] = { 0.0f, -9.0f, -7.0f };   /* longer, and pointing down: the same level direction */
    sh4der_curve_t c, c2;

    CHECK(sh4der_curve_make(&c, eye, fwd, 250.0f, 10.0f, 1.0f) == 1);
    /* side 1: 80 m ahead, behind, left or right lowers the same */
    CHECK(fabsf(sh4der_curve_drop(&c, 10.0f, -60.0f) - sh4der_curve_drop(&c, 90.0f, 20.0f)) < 1.0e-3f);
    CHECK(fabsf(sh4der_curve_drop(&c, 10.0f, -60.0f) - sh4der_curve_drop(&c, -70.0f, 20.0f)) < 1.0e-3f);
    CHECK(fabsf(sh4der_curve_drop(&c, 10.0f, -60.0f) - sh4der_curve_drop(&c, 10.0f, 100.0f)) < 1.0e-3f);
    CHECK(fabsf(sh4der_curve_drop(&c, 10.0f, -60.0f) - 9.8f) < 1.0e-3f);   /* (80 - 10)^2 / 500 */
    /* side 0: only the distance ahead counts */
    CHECK(sh4der_curve_make(&c, eye, fwd, 250.0f, 10.0f, 0.0f) == 1);
    CHECK(sh4der_curve_drop(&c, 90.0f, 20.0f) == 0.0f);
    CHECK(fabsf(sh4der_curve_drop(&c, 10.0f, -60.0f) - sh4der_curve_drop(&c, -50.0f, -60.0f)) < 1.0e-3f);
    /* the forward's length and its height do not matter */
    CHECK(sh4der_curve_make(&c, eye, fwd, 250.0f, 10.0f, 0.7f) == 1);
    CHECK(sh4der_curve_make(&c2, eye, tall, 250.0f, 10.0f, 0.7f) == 1);
    CHECK(fabsf(sh4der_curve_drop(&c, 47.0f, -33.0f) - sh4der_curve_drop(&c2, 47.0f, -33.0f)) < 1.0e-3f);
    /* the side weight is held in 0 .. 1 */
    CHECK(sh4der_curve_make(&c, eye, fwd, 250.0f, 10.0f, 4.0f) == 1 && c.side == 1.0f);
    CHECK(sh4der_curve_make(&c, eye, fwd, 250.0f, 10.0f, -1.0f) == 1 && c.side == 0.0f);
}

static void sphere(void) {
    const float eye[3] = { 0.0f, 0.0f, 0.0f }, fwd[3] = { 0.0f, 0.0f, -1.0f };
    const double r = 400.0;
    sh4der_curve_t c;
    unsigned i;

    CHECK(sh4der_curve_make(&c, eye, fwd, (float)r, 0.0f, 1.0f) == 1);
    for (i = 1; i <= 10u; i++) {
        const double d = r * 0.025 * (double)i, ball = r - sqrt(r * r - d * d);   /* out to a quarter of the radius */

        CHECK(fabs((double)sh4der_curve_drop(&c, 0.0f, (float)-d) - ball) <= 0.02 * ball);
    }
}

static void refused(void) {
    const float eye[3] = { 0.0f, 5.0f, 0.0f }, fwd[3] = { 0.0f, 0.0f, -1.0f }, down[3] = { 0.0f, -1.0f, 0.0f };
    sh4der_curve_t c;

    CHECK(sh4der_curve_make(&c, eye, fwd, 0.0f, 20.0f, 1.0f) == 0 && sh4der_curve_drop(&c, 0.0f, -500.0f) == 0.0f);
    CHECK(sh4der_curve_make(&c, eye, fwd, -5.0f, 20.0f, 1.0f) == 0 && sh4der_curve_drop(&c, 0.0f, -500.0f) == 0.0f);
    CHECK(sh4der_curve_make(&c, eye, fwd, 400.0f, -1.0f, 1.0f) == 0 && sh4der_curve_drop(&c, 0.0f, -500.0f) == 0.0f);
    CHECK(sh4der_curve_make(&c, eye, down, 400.0f, 20.0f, 1.0f) == 0 && sh4der_curve_drop(&c, 0.0f, -500.0f) == 0.0f);
}

static void apply(void) {
    const float eye[3] = { 0.0f, 5.0f, 0.0f }, fwd[3] = { 0.0f, 0.0f, -1.0f };
    float v[4][8], p[3] = { 0.0f, 1.0f, -120.0f };
    sh4der_curve_t c;
    unsigned i, k;

    CHECK(sh4der_curve_make(&c, eye, fwd, 400.0f, 20.0f, 1.0f) == 1);
    for (i = 0; i < 4u; i++)
        for (k = 0; k < 8u; k++) v[i][k] = (float)(10u * i + k);
    for (i = 0; i < 4u; i++) v[i][2] = -50.0f * (float)i;
    sh4der_curve_apply_n(&c, &v[0][0], 4u, 8u);
    for (i = 0; i < 4u; i++) {
        CHECK(fabsf(v[i][1] - ((float)(10u * i + 1u) - sh4der_curve_drop(&c, (float)(10u * i), -50.0f * (float)i))) < 1.0e-4f);
        CHECK(v[i][0] == (float)(10u * i));
        for (k = 3; k < 8u; k++) CHECK(v[i][k] == (float)(10u * i + k));
    }
    sh4der_curve_apply_n(&c, &v[0][0], 4u, 2u);   /* a stride under 3 writes nothing */
    CHECK(v[1][1] < 11.0f && v[0][1] == 1.0f);
    sh4der_curve_apply(&c, p);
    CHECK(fabsf(p[1] - (1.0f - 12.5f)) < 1.0e-3f);   /* (120 - 20)^2 / 800 */
}

/* the horizon: at the reach the line of sight's angle below level is least (nearer and farther ground lies lower); the
   held point lands on the reach along its own direction; the horizon's direction there is that least angle */
static void horizon(void) {
    const float eye[3] = { 2.0f, 6.2f, -30.0f }, fwd[3] = { 0.0f, -0.15f, -1.0f }, h = 6.2f;
    sh4der_curve_t c;
    unsigned a;

    for (a = 0; a < 2u; a++) {
        const float side = a ? 0.4f : 1.0f;
        float r, out[3], x, z;
        unsigned i;

        CHECK(sh4der_curve_make(&c, eye, fwd, 400.0f, 20.0f, side) == 1);
        r = sh4der_curve_reach(&c, h);
        CHECK(fabsf(r - sqrtf(2.0f * 400.0f * h + 400.0f)) < 0.01f);
        for (i = 0; i < 7u; i++) {
            const float az = -0.9f + 0.3f * (float)i, sx = sinf(az), cz = -cosf(az);
            const float m = sqrtf(cosf(az) * cosf(az) + side * sx * sx), rr = r / m;   /* the reach along this direction, metres */
            const float at = (h + sh4der_curve_drop(&c, eye[0] + rr * sx, eye[2] + rr * cz)) / rr;
            const float nearer = (h + sh4der_curve_drop(&c, eye[0] + 0.9f * rr * sx, eye[2] + 0.9f * rr * cz)) / (0.9f * rr);
            const float farther = (h + sh4der_curve_drop(&c, eye[0] + 1.1f * rr * sx, eye[2] + 1.1f * rr * cz)) / (1.1f * rr);

            CHECK(at < nearer && at < farther);
            sh4der_curve_horizon_dir(&c, h, az, out);
            CHECK(fabsf(out[0] - sx) < 1.0e-4f && fabsf(out[2] - cz) < 1.0e-4f);
            CHECK(fabsf(-out[1] - at) < 1.0e-3f * at + 1.0e-5f);
            x = eye[0] + 3.0f * rr * sx; z = eye[2] + 3.0f * rr * cz;
            CHECK(sh4der_curve_hold(&c, r, &x, &z) == 1);
            CHECK(fabsf(x - (eye[0] + rr * sx)) < 0.01f && fabsf(z - (eye[2] + rr * cz)) < 0.01f);
            x = eye[0] + 0.5f * rr * sx; z = eye[2] + 0.5f * rr * cz;
            CHECK(sh4der_curve_hold(&c, r, &x, &z) == 0 && x == eye[0] + 0.5f * rr * sx);
        }
    }
    {   /* a bend that lowers nothing: no reach, a level horizon */
        const float down[3] = { 0.0f, -1.0f, 0.0f };
        float out[3];

        CHECK(sh4der_curve_make(&c, eye, down, 400.0f, 20.0f, 1.0f) == 0);
        CHECK(sh4der_curve_reach(&c, h) > 1.0e29f);
        sh4der_curve_horizon_dir(&c, h, 0.3f, out);
        CHECK(out[1] == 0.0f);
    }
}

/* a ray from the eye: its hit lies on the ray and on the bent ground; under the start it is the flat answer; at the
   horizon's direction it hits near the reach, a little over it it misses */
static void ray(void) {
    const float eye[3] = { -5.0f, 6.2f, 12.0f }, fwd[3] = { 0.2f, -0.15f, -1.0f }, h = 6.2f;
    const float sides[3] = { 0.0f, 0.5f, 1.0f };
    sh4der_curve_t c;
    unsigned s, i, j;
    float out[3], d[3];

    for (s = 0; s < 3u; s++) {
        CHECK(sh4der_curve_make(&c, eye, fwd, 400.0f, 20.0f, sides[s]) == 1);
        for (j = 0; j < 24u; j++)
            for (i = 0; i < 16u; i++) {
                const double az = -1.2 + 2.4 * j / 23.0, dip = 0.02 + 0.6 * i / 15.0;
                const double l = sqrt(c.fx * c.fx + c.fz * c.fz);
                const double hx = (c.fx * cos(az) - c.fz * sin(az)) / l, hz = (c.fz * cos(az) + c.fx * sin(az)) / l;
                double px, py, pz, along, off, flat;

                d[0] = (float)(3.0 * hx); d[1] = (float)(-3.0 * tan(dip)); d[2] = (float)(3.0 * hz);
                if (!sh4der_curve_ray(&c, h, d, out)) {
                    /* a miss only where the flat ground lies past the start, and the bent ground is out of reach */
                    CHECK(h / tan(dip) > 20.0);
                    continue;
                }
                px = out[0] - eye[0]; py = out[1] - h; pz = out[2] - eye[2];
                along = (px * d[0] + py * d[1] + pz * d[2]) / sqrt((double)d[0] * d[0] + (double)d[1] * d[1] + (double)d[2] * d[2]);
                off = sqrt(fabs(px * px + py * py + pz * pz - along * along));
                CHECK(along > 0.0);
                CHECK(off < 0.002 * along + 0.001);   /* on the ray */
                CHECK(fabs(out[1] + want(eye[0], eye[2], fwd[0], fwd[2], 400.0, 20.0, sides[s], out[0], out[2])) < 0.001 + 1.0e-4 * along);
                flat = h / tan(dip);
                if (out[1] == 0.0f) CHECK(fabs(sqrt(px * px + pz * pz) - flat) < 1.0e-3 * flat + 1.0e-3);
                else CHECK(sqrt(px * px + pz * pz) > flat);   /* the bent ground lies lower, so it is met farther out */
            }
        for (j = 0; j < 9u; j++) {          /* the horizon's direction: just under it hits by the reach, just over it misses */
            const float az = -0.8f + 0.2f * (float)j;
            float hd[3], dx, dz, ahead, across, dist;

            sh4der_curve_horizon_dir(&c, h, az, hd);
            d[0] = hd[0]; d[2] = hd[2];
            d[1] = hd[1] * 1.002f;
            CHECK(sh4der_curve_ray(&c, h, d, out) == 1);
            dx = out[0] - c.x; dz = out[2] - c.z;
            ahead = dx * c.fx + dz * c.fz; across = dz * c.fx - dx * c.fz;
            dist = sqrtf(ahead * ahead + c.side * across * across);
            CHECK(dist > 0.85f * sh4der_curve_reach(&c, h) && dist < 1.0001f * sh4der_curve_reach(&c, h));
            d[1] = hd[1] * 0.995f;
            CHECK(sh4der_curve_ray(&c, h, d, out) == 0);
        }
    }
    d[0] = 0.0f; d[1] = -1.0f; d[2] = 0.0f;   /* straight down, upward, and a refused bend */
    CHECK(sh4der_curve_ray(&c, h, d, out) == 1 && out[0] == c.x && out[2] == c.z && out[1] == 0.0f);
    d[1] = 0.1f; d[2] = -1.0f;
    CHECK(sh4der_curve_ray(&c, h, d, out) == 0);
    CHECK(sh4der_curve_make(&c, eye, fwd, -1.0f, 20.0f, 1.0f) == 0);
    d[1] = -0.01f;
    CHECK(sh4der_curve_ray(&c, h, d, out) == 1 && out[1] == 0.0f && fabsf(out[2] - (eye[2] - 620.0f)) < 0.5f);
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    horizon();
    ray();
    formula();
    near_and_smooth();
    sides_and_forward();
    sphere();
    refused();
    apply();
    if (fails) {
        fprintf(stderr, "curve_test: %d failed\n", fails);
        return 1;
    }
    printf("curve_test: ok\n");
    return 0;
}
