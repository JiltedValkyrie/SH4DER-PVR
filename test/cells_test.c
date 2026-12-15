/* SH4DER-PVR: cells test

   test/cells_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.

   Host check of include/sh4der_cells.h: the wrap copies near each edge and corner; a cone's records (count, flags, the
   tip and rim depths, one colour); a side count out of range writes nothing; the depth model at the point, the corners,
   the chords' middles and outside; the depth model against the cone filled through the depth test in plain code
   (sh4der_xray_tri), pixel by pixel; two points split the picture along their bisector; the fog table is 0 at the point
   and 1 at the rim, never falls without bands, and has rings with them; what the table gives a 1/w.
*/

#include <stdio.h>
#include <string.h>
#include "../include/sh4der_cells.h"
#include "../include/sh4der_xray.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
#define NEAR(a, b, e) (sh4der_abs_((a) - (b)) <= (e))

static sh4der_sqsend_rec_t rec[3u * SH4DER_CELLS_SIDES_MAX];
static uint16_t ids[128u * 128u];
static float    zs[128u * 128u];

static void wraps(void) {
    float ox[4], oy[4];

    CHECK(sh4der_cells_wraps(128.0f, 128.0f, 96.0f, 256.0f, ox, oy) == 1u && ox[0] == 128.0f);
    CHECK(sh4der_cells_wraps(10.0f, 128.0f, 96.0f, 256.0f, ox, oy) == 2u && ox[1] == 266.0f && oy[1] == 128.0f);
    CHECK(sh4der_cells_wraps(128.0f, 250.0f, 96.0f, 256.0f, ox, oy) == 2u && ox[1] == 128.0f && oy[1] == -6.0f);
    CHECK(sh4der_cells_wraps(10.0f, 250.0f, 96.0f, 256.0f, ox, oy) == 4u && ox[3] == 266.0f && oy[3] == -6.0f);
}

static void cone(void) {
    unsigned n, i;

    CHECK(sh4der_cells_cone(rec, 0.0f, 0.0f, 10.0f, 2u, 0.0f, 2.0f, 0.5f, 0u) == 0u);
    CHECK(sh4der_cells_cone(rec, 0.0f, 0.0f, 10.0f, SH4DER_CELLS_SIDES_MAX + 1u, 0.0f, 2.0f, 0.5f, 0u) == 0u);
    n = sh4der_cells_cone(rec, 64.0f, 64.0f, 40.0f, 6u, 0.0f, 2.0f, 0.5f, 0xff123456u);
    CHECK(n == 18u);
    for (i = 0; i < n; i++) {
        CHECK(rec[i].flags == (i % 3u == 2u ? 0xf0000000u : 0xe0000000u));
        CHECK(rec[i].z == (i % 3u ? 0.5f : 2.0f));
        CHECK(rec[i].argb == 0xff123456u);
        if (i % 3u) CHECK(NEAR(sh4der_len2_(rec[i].x - 64.0f, rec[i].y - 64.0f), 1600.0f, 0.05f));
    }
    CHECK(NEAR(rec[1].x, 104.0f, 1e-3f) && NEAR(rec[1].y, 64.0f, 1e-3f));   /* the first corner at angle `turn` */
    CHECK(NEAR(rec[17].x, rec[1].x, 1e-3f) && NEAR(rec[17].y, rec[1].y, 1e-3f));   /* and the last triangle closes on it */
}

static void depth(void) {
    const float r = 40.0f, half = SH4DER_CELLS_PI_ / 6.0f, in = r * shz_cosf(half);
    sh4der_xray_buf_t b;
    unsigned x, y, n, worst_px = 0, inside = 0;
    float worst = 0.0f;

    CHECK(NEAR(sh4der_cells_depth(64.0f, 64.0f, 64.0f, 64.0f, r, 6u, 0.0f, 2.0f, 0.5f), 2.0f, 1e-5f));
    CHECK(NEAR(sh4der_cells_depth(64.0f + r - 0.01f, 64.0f, 64.0f, 64.0f, r, 6u, 0.0f, 2.0f, 0.5f), 0.5f, 1e-3f));   /* a corner */
    CHECK(NEAR(sh4der_cells_depth(64.0f + 0.9999f * in * shz_cosf(half), 64.0f + 0.9999f * in * shz_sinf(half), 64.0f, 64.0f, r, 6u, 0.0f, 2.0f, 0.5f), 0.5f, 1e-3f));
    CHECK(sh4der_cells_depth(64.0f + r + 1.0f, 64.0f, 64.0f, 64.0f, r, 6u, 0.0f, 2.0f, 0.5f) < 0.0f);
    CHECK(NEAR(sh4der_cells_depth(64.0f + 0.5f * in * shz_cosf(half), 64.0f + 0.5f * in * shz_sinf(half), 64.0f, 64.0f, r, 6u, 0.0f, 2.0f, 0.5f), 1.25f, 1e-3f));

    /* the model against the cone as the depth test fills it */
    n = sh4der_cells_cone(rec, 60.3f, 66.8f, r, 6u, 0.3f, 2.0f, 0.5f, 0xffffffffu);
    sh4der_xray_buf_init(&b, ids, zs, 128u, 128u, 1.0f, 0.5f);
    sh4der_xray_clear(&b, 0.0001f, 0u);
    for (x = 0; x < n; x += 3u) {
        const float a[3] = { rec[x].x, rec[x].y, rec[x].z }, p[3] = { rec[x + 1u].x, rec[x + 1u].y, rec[x + 1u].z };
        const float c[3] = { rec[x + 2u].x, rec[x + 2u].y, rec[x + 2u].z };

        (void)sh4der_xray_tri(&b, a, p, c, SH4DER_XRAY_CMP_GREATER, 1, 1u);
    }
    for (y = 0; y < 128u; y++)
        for (x = 0; x < 128u; x++) {
            const float m = sh4der_cells_depth((float)x + 0.5f, (float)y + 0.5f, 60.3f, 66.8f, r, 6u, 0.3f, 2.0f, 0.5f);

            if (ids[y * 128u + x] != (m >= 0.0f ? 1u : 0u)) {
                if (m < 0.0f ? m > -2.0f : m < 0.55f) continue;   /* on the rim's edge: the fill rule's */
                worst_px++;
                continue;
            }
            if (m < 0.0f) continue;
            inside++;
            if (sh4der_abs_(zs[y * 128u + x] - m) > worst) worst = sh4der_abs_(zs[y * 128u + x] - m);
        }
    printf("cells: depth model against the filled cone: %u pixels inside, worst %.2e, %u off the rim\n", inside, (double)worst, worst_px);
    CHECK(inside > 3000u && worst < 1e-4f && worst_px == 0u);
}

static void nearest(void) {
    const sh4der_cells_seed_t s[2] = { { 100.0f, 128.0f, 0.5f, 7u }, { 156.0f, 128.0f, 0.5f, 9u } };
    unsigned id;
    float z1, z2;

    CHECK(sh4der_cells_nearest(s, 2u, 256.0f, 96.0f, 32u, 0.0f, 2.0f, 120.0f, 128.0f, &id, &z1, &z2) && id == 7u && z2 >= 0.0f && z1 > z2);
    CHECK(sh4der_cells_nearest(s, 2u, 256.0f, 96.0f, 32u, 0.0f, 2.0f, 136.0f, 128.0f, &id, &z1, &z2) && id == 9u);
    CHECK(sh4der_cells_nearest(s, 2u, 256.0f, 96.0f, 32u, 0.0f, 2.0f, 128.0f, 140.0f, &id, &z1, &z2) && NEAR(z1, z2, 1e-3f));
    /* across the wrap: a point near the left edge reaches the right edge's pixels */
    {
        const sh4der_cells_seed_t w[1] = { { 4.0f, 128.0f, 0.5f, 3u } };

        CHECK(sh4der_cells_nearest(w, 1u, 256.0f, 96.0f, 16u, 0.0f, 2.0f, 250.0f, 128.0f, &id, &z1, &z2) && id == 3u && z1 > 1.8f);
        CHECK(!sh4der_cells_nearest(w, 1u, 256.0f, 96.0f, 16u, 0.0f, 2.0f, 128.0f, 128.0f, &id, &z1, &z2));
    }
}

static void fog(void) {
    float tbl[SH4DER_CELLS_TABLE], last = -1.0f;
    unsigned k, rises = 0;

    sh4der_cells_fog_table(tbl, SH4DER_CELLS_FAR, SH4DER_CELLS_TIP_W, SH4DER_CELLS_RIM_W, 0.3f, 0.4f, 0u);
    for (k = 128u; k-- > 0u;) {              /* from the largest 1/w (the point) down: the fog never falls */
        CHECK(tbl[k] >= last - 1e-6f || k < 80u);
        if (k >= 80u) last = tbl[k];
    }
    CHECK(sh4der_cells_fog_at(tbl, SH4DER_CELLS_FAR, SH4DER_CELLS_TIP_W) == 0.0f);
    CHECK(sh4der_cells_fog_at(tbl, SH4DER_CELLS_FAR, SH4DER_CELLS_RIM_W) == 1.0f);
    CHECK(sh4der_cells_fog_at(tbl, SH4DER_CELLS_FAR, 2.0f - 0.35f * 1.5f) > 0.3f);   /* half way from d0 to d1 */
    CHECK(sh4der_cells_fog_at(tbl, SH4DER_CELLS_FAR, 2.0f - 0.35f * 1.5f) < 0.7f);

    sh4der_cells_fog_table(tbl, SH4DER_CELLS_FAR, SH4DER_CELLS_TIP_W, SH4DER_CELLS_RIM_W, 0.3f, 0.4f, 3u);
    for (k = 90u; k < 112u; k++) rises += tbl[k] > 0.3f && tbl[k + 1u] < 0.1f;
    CHECK(rises >= 2u);                      /* rings of fog inside the cell, each at least one entry */
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    wraps();
    cone();
    depth();
    nearest();
    fog();
    if (fails) { fprintf(stderr, "cells_test: %d failed\n", fails); return 1; }
    printf("cells_test: ok\n");
    return 0;
}
