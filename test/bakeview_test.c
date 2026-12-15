/* SH4DER-PVR: bakeview test

   test/bakeview_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.

   Host check of include/sh4der_bakeview.h: the layouts; the keys (the middle key is no turn, the first and the copy agree);
   the baked bytes of known points; the angles split a rotation and put it back; the line of sight; the cell's keys and
   weights, and its wrap round the turn; a row quad's coordinates land in the middle of the wanted weight step at every
   pixel; the filter model gives a key's byte exactly at weight 0 and a blend in between; the code table; and the whole
   route (bake, filter, 6-bit cut, table) against the true rotation over random turns, at 16 and 8 yaw keys; the roll
   turned into the screen slopes (sh4der_bakeview_roll), against the true projection of objects that bank and roll.
*/

#include <stdio.h>
#include <string.h>
#include "../include/sh4der_bakeview.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

#define SIDE SH4DER_BAKEVIEW_SIDE
static uint8_t tex_x[SIDE * SIDE], tex_y[SIDE * SIDE];

static uint32_t rng = 12345u;
static float rnd(void) {           /* 0 .. 1 */
    rng = rng * 1664525u + 1013904223u;
    return (float)(rng >> 8) * (1.0f / 16777216.0f);
}

static void rot(float yaw, float pitch, float roll, float r[9]) {   /* Rz(roll) Rx(pitch) Ry(yaw) */
    float sy, cy, sp, cp, sr, cr, a[9];
    unsigned i, k;

    sh4der_sincos_(yaw, &sy, &cy);
    sh4der_sincos_(pitch, &sp, &cp);
    sh4der_sincos_(roll, &sr, &cr);
    a[0] = cy;       a[1] = 0.0f; a[2] = sy;
    a[3] = sp * sy;  a[4] = cp;   a[5] = -sp * cy;
    a[6] = -cp * sy; a[7] = sp;   a[8] = cp * cy;
    for (i = 0; i < 3u; i++)
        for (k = 0; k < 3u; k++) {
            const float z0 = i == 0u ? cr : i == 1u ? sr : 0.0f, z1 = i == 0u ? -sr : i == 1u ? cr : 0.0f, z2 = i == 2u ? 1.0f : 0.0f;

            r[3u * i + k] = z0 * a[k] + z1 * a[3u + k] + z2 * a[6u + k];
        }
}

static float wrap(float a) {          /* -pi .. pi */
    const float t = 2.0f * SH4DER_BAKEVIEW_PI_;

    return a - t * sh4der_floor_((a + SH4DER_BAKEVIEW_PI_) / t);
}

static void layouts(void) {
    sh4der_bakeview_layout_t l;

    CHECK(sh4der_bakeview_layout(&l, 16u));
    CHECK(l.bw == 17u && l.bh == 9u && l.across == 15u && l.rows_max == 28u);
    CHECK(sh4der_bakeview_rows(&l, 32u) == 3u && sh4der_bakeview_rows(&l, 48u) == 4u && sh4der_bakeview_rows(&l, 15u) == 1u);
    CHECK(sh4der_bakeview_layout(&l, 8u));
    CHECK(l.bw == 9u && l.across == 28u && sh4der_bakeview_rows(&l, 32u) == 2u);
    CHECK(!sh4der_bakeview_layout(&l, 1u) && !sh4der_bakeview_layout(&l, SIDE));
}

static void keys(void) {
    sh4der_bakeview_layout_t l;
    float r[9], s[9];
    unsigned k;

    sh4der_bakeview_layout(&l, 16u);
    sh4der_bakeview_key(&l, 0u, 4u, r);                      /* yaw 0, pitch 0 */
    for (k = 0; k < 9u; k++) CHECK(sh4der_abs_(r[k] - ((k % 4u) == 0u ? 1.0f : 0.0f)) < 1e-5f);
    sh4der_bakeview_key(&l, 16u, 2u, s);                     /* the copy of the first yaw */
    sh4der_bakeview_key(&l, 0u, 2u, r);
    for (k = 0; k < 9u; k++) CHECK(sh4der_abs_(r[k] - s[k]) < 1e-4f);
    sh4der_bakeview_key(&l, 4u, 4u, r);                      /* a quarter turn: +x goes to -z */
    CHECK(sh4der_abs_(r[6] + 1.0f) < 1e-5f);

    CHECK(sh4der_bakeview_code(-1.0f) == 0u && sh4der_bakeview_code(1.0f) == 255u && sh4der_bakeview_code(0.0f) == 128u);
    CHECK(sh4der_bakeview_code(-3.0f) == 0u && sh4der_bakeview_code(3.0f) == 255u);
}

static void bake(void) {
    sh4der_bakeview_layout_t l;
    const float pts[3][3] = { { 2.0f, 0.0f, 0.0f }, { 0.0f, 2.0f, 0.0f }, { 0.0f, 0.0f, -1.0f } };

    sh4der_bakeview_layout(&l, 16u);
    memset(tex_x, 0xaa, sizeof tex_x);
    CHECK(sh4der_bakeview_bake_xyz(&l, &pts[0][0], sizeof pts[0], 3u, 2.0f, tex_x, tex_y, NULL));
    CHECK(tex_x[sh4der_bakeview_texel(&l, 0u, 0u, 4u)] == 255u && tex_y[sh4der_bakeview_texel(&l, 0u, 0u, 4u)] == 128u);
    CHECK(tex_y[sh4der_bakeview_texel(&l, 1u, 0u, 4u)] == 255u);
    CHECK(tex_x[sh4der_bakeview_texel(&l, 2u, 4u, 4u)] == 64u);                 /* (0, 0, -1) a quarter turn: x = -0.5 r */
    CHECK(tex_x[sh4der_bakeview_texel(&l, 0u, 0u, 0u)] == tex_x[sh4der_bakeview_texel(&l, 0u, 16u, 0u)]);
    CHECK(tex_x[sh4der_normalmap_twiddle(255u, 255u)] == 0xaau);                 /* no vertex owns it: left alone */
    CHECK(!sh4der_bakeview_bake_xyz(&l, &pts[0][0], sizeof pts[0], 3u, 0.0f, tex_x, tex_y, NULL));
    CHECK(!sh4der_bakeview_bake_xyz(&l, &pts[0][0], sizeof pts[0], 15u * 28u + 1u, 1.0f, tex_x, tex_y, NULL));

    {
        const float n[3] = { 0.0f, 0.0f, 1.0f }, light[3] = { 0.0f, 0.0f, 1.0f };

        CHECK(sh4der_bakeview_bake_light(&l, n, sizeof n, 1u, light, 0.25f, 0.5f, tex_x));
        CHECK(tex_x[sh4der_bakeview_texel(&l, 0u, 0u, 4u)] == 191u);            /* 0.75 */
        CHECK(tex_x[sh4der_bakeview_texel(&l, 0u, 8u, 4u)] == 64u);             /* facing away: ambient alone */
    }
}

static void angles(void) {
    unsigned n;
    float worst = 0.0f;

    for (n = 0; n < 2000u; n++) {
        const float y = (rnd() * 2.0f - 1.0f) * 3.1f, p = (rnd() * 2.0f - 1.0f) * 1.5f, ro = (rnd() * 2.0f - 1.0f) * 3.1f;
        float r[9], s[9], a, b, c;
        unsigned k;

        rot(y, p, ro, r);
        sh4der_bakeview_angles(r, &a, &b, &c);
        rot(a, b, c, s);
        for (k = 0; k < 9u; k++) if (sh4der_abs_(r[k] - s[k]) > worst) worst = sh4der_abs_(r[k] - s[k]);
        if (n < 20u) CHECK(sh4der_abs_(wrap(a - y)) < 2e-3f && sh4der_abs_(b - p) < 2e-3f && sh4der_abs_(wrap(c - ro)) < 2e-3f);
    }
    CHECK(worst < 2e-3f);
    {   /* straight up: roll 0, the yaw keeps the turn */
        float r[9], s[9], a, b, c;
        unsigned k;

        rot(0.7f, 0.5f * SH4DER_BAKEVIEW_PI_, 0.0f, r);
        sh4der_bakeview_angles(r, &a, &b, &c);
        CHECK(c == 0.0f);
        rot(a, b, c, s);
        for (k = 0; k < 9u; k++) CHECK(sh4der_abs_(r[k] - s[k]) < 2e-3f);
    }
}

static void los(void) {
    const float eye[3] = { 0, 0, 0 }, ahead[3] = { 0, 0, -5 }, up[3] = { 0, 1, 0 }, above[3] = { 0, 5, 0 };
    float b[9], m[9] = { 1, 0, 0, 0, 1, 0, 0, 0, 1 }, r[9];
    unsigned k;

    CHECK(sh4der_bakeview_los(eye, ahead, up, b));
    for (k = 0; k < 9u; k++) CHECK(sh4der_abs_(b[k] - m[k]) < 1e-6f);
    sh4der_bakeview_rel(b, m, r);
    for (k = 0; k < 9u; k++) CHECK(sh4der_abs_(r[k] - m[k]) < 1e-6f);
    CHECK(!sh4der_bakeview_los(eye, eye, up, b));
    CHECK(!sh4der_bakeview_los(eye, above, up, b));
}

static void cells(void) {
    sh4der_bakeview_layout_t l;
    sh4der_bakeview_cell_t c;
    const float step = 2.0f * SH4DER_BAKEVIEW_PI_ / 16.0f, pstep = SH4DER_BAKEVIEW_PI_ / 8.0f;

    sh4der_bakeview_layout(&l, 16u);
    sh4der_bakeview_cell(&l, step * (3.0f + 10.0f / 32.0f), pstep * 1.25f, &c);
    CHECK(c.i == 3u && c.wu == 10u && c.j == 5u && c.wv == 8u);
    sh4der_bakeview_cell(&l, -0.0001f, 0.0f, &c);              /* just under a whole turn: back to key 0 */
    CHECK(c.i == 0u && c.wu == 0u && c.j == 4u && c.wv == 0u);
    sh4der_bakeview_cell(&l, step * 15.5f, 0.5f * SH4DER_BAKEVIEW_PI_, &c);   /* the top pitch key, weight 0 */
    CHECK(c.i == 15u && c.wu == 16u && c.j == 8u && c.wv == 0u);
    sh4der_bakeview_cell(&l, 0.0f, -3.0f, &c);
    CHECK(c.j == 0u && c.wv == 0u);
    sh4der_bakeview_cell(&l, 4.0f * 2.0f * SH4DER_BAKEVIEW_PI_ + step * 2.0f, 0.0f, &c);
    CHECK(c.i == 2u && c.wu == 0u);
    sh4der_bakeview_cell(&l, step * (7.0f + 9.0f / 32.0f), pstep * (-2.0f + 5.0f / 32.0f), &c);
    CHECK(sh4der_abs_(sh4der_bakeview_cell_yaw(&l, &c) - step * (7.0f + 9.0f / 32.0f)) < 1e-4f);
    CHECK(sh4der_abs_(sh4der_bakeview_cell_pitch(&c) - pstep * (-2.0f + 5.0f / 32.0f)) < 1e-4f);
}

/* every pixel of a row reads its own entry's block, at the wanted key and weight, in the middle of the step */
static void rows(void) {
    sh4der_bakeview_layout_t l;
    unsigned yk;

    for (yk = 8u; yk <= 16u; yk += 8u) {
        sh4der_bakeview_cell_t c = { 5u, 4u, 13u, 30u };
        sh4der_bakeview_row_t q;
        unsigned p, h;

        sh4der_bakeview_layout(&l, yk);
        for (h = 0; h < 4u; h++) {
            const float sample = (h & 1u) ? 0.5f : 0.0f, half = (h & 2u) ? 0.5f : 0.0f;

            sh4der_bakeview_row(&l, &c, 2u, 3.0f, 7.0f, sample, half, &q);
            CHECK(q.x1 - q.x0 == (float)l.across && q.y1 - q.y0 == 1.0f);
            for (p = 0; p < l.across; p++) {
                const float t = ((float)p + sample) / (float)l.across;
                const float U = (q.u0 + (q.u1 - q.u0) * t) * (float)SIDE - half, V = q.v * (float)SIDE - half;
                const float wu = (U - sh4der_floor_(U)) * 32.0f, wv = (V - sh4der_floor_(V)) * 32.0f;

                CHECK((unsigned)U == p * l.bw + c.i && (unsigned)V == 2u * l.bh + c.j);
                CHECK(sh4der_abs_(wu - (float)c.wu - 0.5f) < 0.05f && sh4der_abs_(wv - (float)c.wv - 0.5f) < 0.05f);
            }
        }
    }
}

static void filter(void) {
    unsigned x, y;

    for (y = 0; y < SIDE; y++)
        for (x = 0; x < SIDE; x++) tex_x[sh4der_normalmap_twiddle(x, y)] = (uint8_t)((x * 7u + y * 13u) & 255u);
    /* weight 0: the texel itself, with and without the half texel */
    CHECK(sh4der_bakeview_filter(tex_x, 10.0f + 0.5f / 32.0f, 20.0f + 0.5f / 32.0f, 0.0f) == ((10u * 7u + 20u * 13u) & 255u));
    CHECK(sh4der_bakeview_filter(tex_x, 10.5f + 0.5f / 32.0f, 20.5f + 0.5f / 32.0f, 0.5f) == ((10u * 7u + 20u * 13u) & 255u));
    /* half way across: (a 16 + b 16) >> 5, then down */
    {
        const unsigned a = tex_x[sh4der_normalmap_twiddle(3u, 4u)], b = tex_x[sh4der_normalmap_twiddle(4u, 4u)];

        CHECK(sh4der_bakeview_filter(tex_x, 3.5f + 0.5f / 32.0f, 4.0f + 0.5f / 32.0f, 0.0f) == ((a * 16u + b * 16u) >> 5));
    }
    /* the texture repeats */
    CHECK(sh4der_bakeview_filter(tex_x, 256.0f + 0.5f / 32.0f, 1.0f + 0.5f / 32.0f, 0.0f) == tex_x[sh4der_normalmap_twiddle(0u, 1u)]);
}

static void table(void) {
    float t[SH4DER_BAKEVIEW_CODES];

    sh4der_bakeview_table(t, 100.0f, 50.0f, 0u);
    CHECK(sh4der_abs_(t[0] - (100.0f + 50.0f * (1.5f * 2.0f / 255.0f - 1.0f))) < 1e-4f);
    CHECK(sh4der_abs_(t[63] - (100.0f + 50.0f * (253.5f * 2.0f / 255.0f - 1.0f))) < 1e-4f);
    CHECK(t[32] > 100.0f && t[31] < 100.0f);
    sh4der_bakeview_table(t, 0.0f, -1.0f, 3u);            /* 3 bits: eight buckets, each its middle */
    CHECK(t[0] == t[7] && t[8] == t[15] && t[0] != t[8] && t[0] > 0.0f);
    CHECK(sh4der_bakeview_g6(255u) == 63u && sh4der_bakeview_g6(3u) == 0u && sh4der_bakeview_g6_565(0x07e0u) == 63u);
}

/* The whole route against the true rotation: random points on the unit sphere as one object's vertices, random turns. */
static float route(unsigned yk, float *mean) {
    sh4der_bakeview_layout_t l;
    float pts[60][3], worst = 0.0f, sum = 0.0f;
    unsigned n, e, count = 0;

    sh4der_bakeview_layout(&l, yk);
    for (e = 0; e < 60u; e++) {
        float v[3] = { rnd() * 2.0f - 1.0f, rnd() * 2.0f - 1.0f, rnd() * 2.0f - 1.0f };

        sh4der_norm3_(v);
        pts[e][0] = v[0]; pts[e][1] = v[1]; pts[e][2] = v[2];
    }
    memset(tex_x, 0, sizeof tex_x);
    memset(tex_y, 0, sizeof tex_y);
    CHECK(sh4der_bakeview_bake_xyz(&l, &pts[0][0], sizeof pts[0], 60u, 1.0f, tex_x, tex_y, NULL));
    for (n = 0; n < 400u; n++) {
        const float yaw = rnd() * 6.2831853f, pitch = (rnd() * 2.0f - 1.0f) * 1.5707963f;
        float r[9], tx[SH4DER_BAKEVIEW_CODES], ty[SH4DER_BAKEVIEW_CODES];
        sh4der_bakeview_cell_t c;
        unsigned b;

        rot(yaw, pitch, 0.0f, r);
        sh4der_bakeview_cell(&l, yaw, pitch, &c);
        sh4der_bakeview_table(tx, 0.0f, 1.0f, 0u);
        sh4der_bakeview_table(ty, 0.0f, 1.0f, 0u);
        for (b = 0; b < sh4der_bakeview_rows(&l, 60u); b++) {
            sh4der_bakeview_row_t q;
            unsigned p;

            sh4der_bakeview_row(&l, &c, b, 0.0f, 0.0f, 0.5f, 0.5f, &q);
            for (p = 0; p < l.across && b * l.across + p < 60u; p++) {
                const unsigned i = b * l.across + p;
                const float x = tx[sh4der_bakeview_g6(sh4der_bakeview_pixel(tex_x, &q, p, 0.5f, 0.5f))];
                const float y = ty[sh4der_bakeview_g6(sh4der_bakeview_pixel(tex_y, &q, p, 0.5f, 0.5f))];
                const float dx = x - sh4der_dot3_(r, pts[i]), dy = y - sh4der_dot3_(r + 3, pts[i]);
                const float d = sh4der_sqrt_(dx * dx + dy * dy);

                if (d > worst) worst = d;
                sum += d;
                count++;
            }
        }
    }
    *mean = sum / (float)count;
    return worst;
}

/* the true projection of a point, for the slopes */
static void project(const sh4der_bakeview_cam_t *c, const float p[3], float *X, float *Y) {
    const float d[3] = { p[0] - c->eye[0], p[1] - c->eye[1], p[2] - c->eye[2] };
    const float z = sh4der_dot3_(c->fwd, d);

    *X = c->cx + c->focal * sh4der_dot3_(c->right, d) / z;
    *Y = c->cy - c->focal * sh4der_dot3_(c->up, d) / z;
}

static void screen(void) {
    sh4der_bakeview_cam_t c = { { 0, 2, 0 }, { 1, 0, 0 }, { 0, 1, 0 }, { 0, 0, -1 }, 600.0f, 320.0f, 240.0f };
    const float centres[3][3] = { { 0, 2, -10 }, { 5, -1, -12 }, { -6, 4, -9 } };
    unsigned n;

    for (n = 0; n < 3u; n++) {
        float b[9], X = 0.0f, Y = 0.0f, z = 0.0f, jx[2] = { 0 }, jy[2] = { 0 }, tx, ty;
        unsigned k;

        CHECK(sh4der_bakeview_los(c.eye, centres[n], c.up, b));
        CHECK(sh4der_bakeview_screen(&c, centres[n], b, &X, &Y, &z, jx, jy));
        project(&c, centres[n], &tx, &ty);
        CHECK(sh4der_abs_(X - tx) < 1e-3f && sh4der_abs_(Y - ty) < 1e-3f);
        CHECK(sh4der_abs_(z - (c.eye[2] - centres[n][2])) < 1e-4f);     /* forward is -z */
        for (k = 0; k < 3u; k++) {          /* a small step along each line-of-sight row against the slopes */
            const float h = 1e-2f;
            const float p[3] = { centres[n][0] + h * b[3u * k], centres[n][1] + h * b[3u * k + 1u], centres[n][2] + h * b[3u * k + 2u] };
            float px, py;

            project(&c, p, &px, &py);
            if (k < 2u) {
                CHECK(sh4der_abs_((px - tx) / h - jx[k]) < 0.5f && sh4der_abs_((py - ty) / h - jy[k]) < 0.5f);
            } else {                       /* along the line of sight: no move on screen */
                CHECK(sh4der_abs_(px - tx) < 1e-2f && sh4der_abs_(py - ty) < 1e-2f);
            }
        }
    }
    {
        const float behind[3] = { 0, 2, 5 };
        float b[9], X, Y, z, jx[2], jy[2];

        CHECK(sh4der_bakeview_los(c.eye, behind, c.up, b));
        CHECK(!sh4der_bakeview_screen(&c, behind, b, &X, &Y, &z, jx, jy));
    }
}

/* The roll in the slopes. First the algebra: the turned slopes on the unrolled offsets give what the slopes as they were
   give on the rolled offsets. Then the whole route for objects with a full turn in the world, bank included, against
   the true projection of every vertex: with the slopes turned by the roll, and without (the roll left out), in pixels
   and in screen radii. */
static float rolled(float *mean, float *mean_flat, float *radius_px) {
    sh4der_bakeview_layout_t l;
    sh4der_bakeview_cam_t c = { { 0, 6, 10 }, { 1, 0, 0 }, { 0, 0, 0 }, { 0, 0, 0 }, 517.0f, 320.0f, 240.0f };
    const float R = 0.8f;
    float look[3] = { 0.0f, -0.45f, -1.0f };
    float pts[45][3], worst = 0.0f, sum = 0.0f, sum_flat = 0.0f, rsum = 0.0f;
    unsigned n, e, k, count = 0, objs = 0;

    for (n = 0; n < 200u; n++) {           /* the algebra */
        float jx[2] = { rnd() * 200.0f - 100.0f, rnd() * 200.0f - 100.0f }, jy[2] = { rnd() * 200.0f - 100.0f, rnd() * 200.0f - 100.0f };
        const float roll = (rnd() * 2.0f - 1.0f) * 9.0f, kx = rnd() * 2.0f - 1.0f, ky = rnd() * 2.0f - 1.0f;
        float s, co, x, y, a, b;

        sh4der_sincos_(roll, &s, &co);
        x = co * kx - s * ky;              /* Rz(roll) on the offsets */
        y = s * kx + co * ky;
        a = jx[0] * x + jx[1] * y;
        b = jy[0] * x + jy[1] * y;
        sh4der_bakeview_roll(roll, jx, jy);
        CHECK(sh4der_abs_(jx[0] * kx + jx[1] * ky - a) < 1e-3f && sh4der_abs_(jy[0] * kx + jy[1] * ky - b) < 1e-3f);
        if (n == 0u) {
            float z[2] = { 3.0f, -4.0f }, w[2] = { 5.0f, 6.0f };

            sh4der_bakeview_roll(0.0f, z, w);
            CHECK(z[0] == 3.0f && z[1] == -4.0f && w[0] == 5.0f && w[1] == 6.0f);
        }
    }

    sh4der_norm3_(look);
    for (k = 0; k < 3u; k++) c.fwd[k] = look[k];
    sh4der_cross_(c.fwd, (const float[3]){ 0.0f, 1.0f, 0.0f }, c.right);
    sh4der_norm3_(c.right);
    sh4der_cross_(c.right, c.fwd, c.up);
    sh4der_bakeview_layout(&l, 16u);
    for (e = 0; e < 45u; e++) {
        float v[3] = { rnd() * 2.0f - 1.0f, rnd() * 2.0f - 1.0f, rnd() * 2.0f - 1.0f };

        sh4der_norm3_(v);
        pts[e][0] = v[0]; pts[e][1] = v[1]; pts[e][2] = v[2];
    }
    memset(tex_x, 0, sizeof tex_x);
    memset(tex_y, 0, sizeof tex_y);
    CHECK(sh4der_bakeview_bake_xyz(&l, &pts[0][0], sizeof pts[0], 45u, 1.0f, tex_x, tex_y, NULL));
    for (n = 0; n < 300u; n++) {
        const float centre[3] = { (rnd() * 2.0f - 1.0f) * 6.0f, rnd() * 3.0f, -(rnd() * 8.0f + 2.0f) };
        float m[9], b[9], r[9], yaw, pitch, roll, X, Y, depth, jx[2], jy[2], fx[2], fy[2];
        sh4der_bakeview_cell_t cell;
        unsigned row;

        rot(rnd() * 6.2831853f, (rnd() * 2.0f - 1.0f) * 1.2f, (rnd() * 2.0f - 1.0f) * 6.2831853f, m);
        if (!sh4der_bakeview_los(c.eye, centre, c.up, b) || !sh4der_bakeview_screen(&c, centre, b, &X, &Y, &depth, jx, jy)) continue;
        sh4der_bakeview_rel(b, m, r);
        sh4der_bakeview_angles(r, &yaw, &pitch, &roll);
        sh4der_bakeview_cell(&l, yaw, pitch, &cell);
        fx[0] = jx[0]; fx[1] = jx[1]; fy[0] = jy[0]; fy[1] = jy[1];
        sh4der_bakeview_roll(roll, jx, jy);
        rsum += c.focal * R / depth;
        objs++;
        for (row = 0; row < sh4der_bakeview_rows(&l, 45u); row++) {
            sh4der_bakeview_row_t q;
            unsigned p;

            sh4der_bakeview_row(&l, &cell, row, 0.0f, 0.0f, 0.5f, 0.5f, &q);
            for (p = 0; p < l.across && row * l.across + p < 45u; p++) {
                const unsigned i = row * l.across + p;
                const float vx = R * sh4der_bakeview_value(sh4der_bakeview_g6(sh4der_bakeview_pixel(tex_x, &q, p, 0.5f, 0.5f)), 0u);
                const float vy = R * sh4der_bakeview_value(sh4der_bakeview_g6(sh4der_bakeview_pixel(tex_y, &q, p, 0.5f, 0.5f)), 0u);
                const float w[3] = { centre[0] + R * sh4der_dot3_(m, pts[i]), centre[1] + R * sh4der_dot3_(m + 3, pts[i]), centre[2] + R * sh4der_dot3_(m + 6, pts[i]) };
                float tx, ty, d, df;

                project(&c, w, &tx, &ty);
                d = sh4der_sqrt_((X + jx[0] * vx + jx[1] * vy - tx) * (X + jx[0] * vx + jx[1] * vy - tx)
                               + (Y + jy[0] * vx + jy[1] * vy - ty) * (Y + jy[0] * vx + jy[1] * vy - ty));
                df = sh4der_sqrt_((X + fx[0] * vx + fx[1] * vy - tx) * (X + fx[0] * vx + fx[1] * vy - tx)
                                + (Y + fy[0] * vx + fy[1] * vy - ty) * (Y + fy[0] * vx + fy[1] * vy - ty));
                if (d > worst) worst = d;
                sum += d;
                sum_flat += df;
                count++;
            }
        }
    }
    CHECK(objs > 250u);
    *mean = sum / (float)count;
    *mean_flat = sum_flat / (float)count;
    *radius_px = rsum / (float)objs;
    return worst;
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    float w16, w8, m16, m8, wr, mr, mf, rp;

    screen();
    wr = rolled(&mr, &mf, &rp);
    printf("bakeview: rolled objects against the true projection, mean radius %.1f px: worst %.2f px, mean %.2f px; "
           "the roll left out, mean %.2f px\n", (double)rp, (double)wr, (double)mr, (double)mf);
    CHECK(mr < 0.06f * rp && wr < 0.3f * rp);   /* the stored views' shrink, the 6-bit read-back, one depth per object */
    CHECK(mf > 4.0f * mr);                      /* without the turned slopes a banked object is drawn level */

    layouts();
    keys();
    bake();
    angles();
    los();
    cells();
    rows();
    filter();
    table();
    w16 = route(16u, &m16);
    w8 = route(8u, &m8);
    printf("bakeview: the whole route against the true rotation, in radii: 16 yaw keys worst %.4f mean %.4f; 8 keys worst %.4f mean %.4f\n",
           (double)w16, (double)m16, (double)w8, (double)m8);
    CHECK(w16 < 0.08f && m16 < 0.03f);       /* 22.5 degree keys: the shrink between keys plus the 6-bit read-back */
    CHECK(w8 > w16 && w8 < 0.25f);
    if (fails) { printf("bakeview_test: %d failed\n", fails); return 1; }
    printf("bakeview_test: ok\n");
    return 0;
}
