/* SH4DER-PVR: host test of include/sh4der_modbox.h (modifier-volume masks)

   test/modbox_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.
   Needs: SH4ZAM

   Checks that a box and an extruded shape are closed (every edge of their triangles shared by exactly two), that their
   faces point outward and their caps and sides are flat, that the pixel test counted from the projected triangles
   (what the chip does) agrees with the prism's own test in world space at random points seen from random views, that
   a prism across the near plane is refused, and each reading's table of what an exclusion volume does.

   Build: gcc -O2 -std=gnu11 -Wall -Wextra -Werror -Iinclude -Ithird_party/sh4zam/include -Ithird_party/kosmaths/include
              test/modbox_test.c third_party/sh4zam/source/sw/shz_xmtrx_sw.c -lm */

#include <stdio.h>
#include <math.h>
#include "sh4der_modbox.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static uint32_t seed = 12345u;
static float rnd(float lo, float hi) {
    seed = seed * 1664525u + 1013904223u;
    return lo + (hi - lo) * (float)(seed >> 8) * (1.0f / 16777216.0f);
}

/* every undirected edge of the triangle list used by exactly two triangles */
static int closed(const sh4der_modbox_t *m) {
    unsigned use[SH4DER_MODBOX_CORNERS_MAX][SH4DER_MODBOX_CORNERS_MAX] = { { 0u } };
    unsigned k, e, a, b, idx[3];

    for (k = 0; k < sh4der_modbox_ntri(m); k++) {
        sh4der_modbox_tri(m, k, idx);
        if (idx[0] == idx[1] || idx[1] == idx[2] || idx[0] == idx[2]) return 0;
        for (e = 0; e < 3u; e++) {
            a = idx[e]; b = idx[(e + 1u) % 3u];
            use[a < b ? a : b][a < b ? b : a]++;
        }
    }
    for (a = 0; a < 2u * m->n; a++)
        for (b = a + 1u; b < 2u * m->n; b++)
            if (use[a][b] != 0u && use[a][b] != 2u) return 0;
    return 1;
}

/* every corner on or inside every face, and every face's own corners on its plane */
static float off_plane(const sh4der_modbox_t *m) {
    float worst = 0.0f;
    unsigned i, c;

    for (i = 0; i < m->n + 2u; i++)
        for (c = 0; c < 2u * m->n; c++) {
            const float s = sh4der_dot3_(m->plane[i], m->p[c]) - m->plane[i][3];

            if (s > worst) worst = s;
        }
    for (i = 0; i < m->n; i++) {                 /* the side's fourth corner, bottom i + 1 */
        const float s = fabsf(sh4der_dot3_(m->plane[i], m->p[m->n + (i + 1u) % m->n]) - m->plane[i][3]);

        if (s > worst) worst = s;
    }
    for (c = 0; c < m->n; c++) {                 /* the caps */
        const float s0 = fabsf(sh4der_dot3_(m->plane[m->n], m->p[c]) - m->plane[m->n][3]);
        const float s1 = fabsf(sh4der_dot3_(m->plane[m->n + 1u], m->p[m->n + c]) - m->plane[m->n + 1u][3]);

        if (s0 > worst) worst = s0;
        if (s1 > worst) worst = s1;
    }
    return worst;
}

static void shapes(void) {
    const float lo[3] = { -1.0f, -0.5f, -2.0f }, hi[3] = { 2.0f, 1.5f, 0.5f };
    const float dir[3] = { 0.55f, -1.0f, -0.6f }, up[3] = { 0.0f, 1.0f, 0.0f };
    sh4der_modbox_t m;
    unsigned n, i;

    CHECK(sh4der_modbox_box(&m, lo, hi) && m.n == 4u && sh4der_modbox_ntri(&m) == 12u && closed(&m) && off_plane(&m) < 1e-5f);
    {
        const float in[3] = { 0.5f, 0.5f, -0.75f }, out[6][3] = { { -1.1f, 0.5f, 0.0f }, { 2.1f, 0.5f, 0.0f }, { 0.0f, -0.6f, 0.0f },
                                                                    { 0.0f, 1.6f, 0.0f }, { 0.0f, 0.5f, -2.1f }, { 0.0f, 0.5f, 0.6f } };

        CHECK(sh4der_modbox_inside(&m, in));
        for (i = 0; i < 6u; i++) CHECK(!sh4der_modbox_inside(&m, out[i]));
    }
    for (n = 3u; n <= SH4DER_MODBOX_SIDES_MAX; n++) {   /* a regular n-gon on a tilted card, pushed along the light */
        float poly[SH4DER_MODBOX_SIDES_MAX][3];

        for (i = 0; i < n; i++) {
            const float a = 6.2831853f * (float)i / (float)n;

            poly[i][0] = 0.8f * cosf(a);
            poly[i][1] = 3.0f + 0.3f * sinf(a);
            poly[i][2] = -5.0f + 0.8f * sinf(a);
        }
        CHECK(sh4der_modbox_extrude(&m, (const float (*)[3])poly, n, dir, SH4DER_MODBOX_LIFT, -0.3f));
        CHECK(m.n == n && sh4der_modbox_ntri(&m) == 4u * n - 4u && sh4der_modbox_ntri(&m) <= SH4DER_MODBOX_TRIS_MAX);
        CHECK(closed(&m) && off_plane(&m) < 1e-4f);
        for (i = 0; i < n; i++) CHECK(fabsf(m.p[n + i][1] + 0.3f) < 1e-5f);
    }
    {
        const float tri[3][3] = { { 0.0f, 1.0f, 0.0f }, { 1.0f, 1.0f, 0.0f }, { 0.0f, 1.0f, 1.0f } };

        CHECK(!sh4der_modbox_extrude(&m, tri, 3u, up, 0.0f, -0.3f) && m.n == 0u);       /* light going up */
        CHECK(!sh4der_modbox_extrude(&m, tri, 3u, dir, 0.0f, 2.0f) && m.n == 0u);       /* shape under the floor */
        CHECK(!sh4der_modbox_prism(&m, tri, tri, 3u) && m.n == 0u);                     /* flat: no volume */
        CHECK(!sh4der_modbox_inside(&m, tri[0]) && sh4der_modbox_ntri(&m) == 0u);
    }
}

/* the chip's parity count against the world test, from random views */
static void parity(void) {
    unsigned trial, s, agree = 0u, differ = 0u, tested = 0u, skipped = 0u, covered_out = 0u;

    for (trial = 0; trial < 40u; trial++) {
        const float eye[3] = { rnd(-4.0f, 4.0f), rnd(3.0f, 8.0f), rnd(6.0f, 10.0f) }, at[3] = { rnd(-1.0f, 1.0f), 0.0f, rnd(-3.0f, 0.0f) };
        const float lo[3] = { rnd(-3.0f, -0.5f), -0.5f, rnd(-4.0f, -1.5f) };
        const float hi[3] = { lo[0] + rnd(1.0f, 4.0f), rnd(0.5f, 3.0f), lo[2] + rnd(1.0f, 4.0f) };
        float scr[SH4DER_MODBOX_CORNERS_MAX][3], vw[SH4DER_MODBOX_CORNERS_MAX][3];
        sh4der_modbox_view_t v;
        sh4der_modbox_t m;

        if (!sh4der_modbox_view(&v, eye, at, 300.0f, 160.0f, 120.0f, SH4DER_MODBOX_NEAR) || !sh4der_modbox_box(&m, lo, hi)) { fails++; continue; }
        if (!sh4der_modbox_project(&v, &m, scr, vw)) { fails++; continue; }
        for (s = 0; s < 2000u; s++) {
            const float q[3] = { rnd(lo[0] - 1.0f, hi[0] + 1.0f), rnd(-0.4f, hi[1] + 0.5f), rnd(lo[2] - 1.0f, hi[2] + 1.0f) };
            float qv[3], qs[3], margin = 1e9f;
            int in, cov;
            unsigned i;

            for (i = 0; i < m.n + 2u; i++) {
                const float d = fabsf(sh4der_dot3_(m.plane[i], q) - m.plane[i][3]);

                if (d < margin) margin = d;
            }
            sh4der_modbox_to_view(&v, q, qv);
            if (margin < 0.02f || qv[2] <= v.near) { skipped++; continue; }
            sh4der_modbox_to_screen(&v, qv, qs);
            sh4der_modbox_sample(&m, (const float (*)[3])scr, qs[0], qs[1], qs[2], &in, &cov);
            tested++;
            if (in == sh4der_modbox_inside(&m, q)) agree++; else differ++;
            covered_out += in && !cov;
        }
    }
    printf("modbox: parity count against the world test: %u agree, %u differ of %u (%u near a face, left out)\n", agree, differ, tested, skipped);
    CHECK(differ == 0u && covered_out == 0u && tested > 50000u);
}

static void views(void) {
    const float eye[3] = { 0.0f, 2.0f, 5.0f }, at[3] = { 0.0f, 2.0f, 0.0f }, lo[3] = { -1.0f, 0.0f, 4.0f }, hi[3] = { 1.0f, 1.0f, 6.0f };
    float scr[SH4DER_MODBOX_CORNERS_MAX][3], vw[SH4DER_MODBOX_CORNERS_MAX][3], p[3], o[3];
    sh4der_modbox_view_t v;
    sh4der_modbox_t m;

    CHECK(!sh4der_modbox_view(&v, eye, eye, 300.0f, 0.0f, 0.0f, 0.3f));
    CHECK(sh4der_modbox_view(&v, eye, at, 300.0f, 160.0f, 120.0f, 0.3f));
    CHECK(sh4der_modbox_box(&m, lo, hi) && !sh4der_modbox_project(&v, &m, scr, vw));   /* the box holds the eye */
    p[0] = 1.0f; p[1] = 3.0f; p[2] = 3.0f;
    sh4der_modbox_to_view(&v, p, o);
    CHECK(fabsf(o[0] - 1.0f) < 1e-5f && fabsf(o[1] - 1.0f) < 1e-5f && fabsf(o[2] - 2.0f) < 1e-5f);
    sh4der_modbox_to_screen(&v, o, p);
    CHECK(fabsf(p[0] - 310.0f) < 1e-3f && fabsf(p[1] + 30.0f) < 1e-3f && fabsf(p[2] - 0.5f) < 1e-6f);
}

static void readings(void) {
    unsigned r;
    int f, in, cov;

    for (r = 0; r < SH4DER_MODBOX_READINGS; r++)
        for (f = 0; f < 2; f++)
            for (in = 0; in < 2; in++)
                for (cov = in; cov < 2; cov++) {      /* inside implies covered */
                    const int inc = sh4der_modbox_apply(f, SH4DER_MODBOX_INCLUDE, r, in, cov);
                    const int exc = sh4der_modbox_apply(f, SH4DER_MODBOX_EXCLUDE, r, in, cov);

                    CHECK(inc == (f || in));
                    if (r == SH4DER_MODBOX_WORDS)   CHECK(exc == (f && !in));
                    if (r == SH4DER_MODBOX_FORMULA) CHECK(exc == (cov ? (f && in) : f));
                    if (r == SH4DER_MODBOX_IGNORED) CHECK(exc == f);
                    if (r == SH4DER_MODBOX_UNION)   CHECK(exc == (f || in));
                }
    /* where the volume covers the screen, the words and the formula give opposite answers on a set flag */
    CHECK(sh4der_modbox_apply(1, SH4DER_MODBOX_EXCLUDE, SH4DER_MODBOX_WORDS, 1, 1) == 0 && sh4der_modbox_apply(1, SH4DER_MODBOX_EXCLUDE, SH4DER_MODBOX_FORMULA, 1, 1) == 1);
    CHECK(sh4der_modbox_apply(1, SH4DER_MODBOX_EXCLUDE, SH4DER_MODBOX_WORDS, 0, 1) == 1 && sh4der_modbox_apply(1, SH4DER_MODBOX_EXCLUDE, SH4DER_MODBOX_FORMULA, 0, 1) == 0);
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    shapes();
    parity();
    views();
    readings();
    if (fails) { fprintf(stderr, "modbox_test: %d failed\n", fails); return 1; }
    printf("modbox_test: ok\n");
    return 0;
}
