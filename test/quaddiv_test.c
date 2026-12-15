/* SH4DER-PVR: host test of include/sh4der_quaddiv.h (divide by interpolation)

   test/quaddiv_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.
   Needs: SH4ZAM

   Checks that p and q put n / d where it belongs in the range (and refuse what is outside, with p = q = 1); the
   function texture's twiddled layout, its rows and its steps; that the chip's interpolation at a pixel's centre gives q / (p + q); that the
   coarse pass's pixel gives the answer to half a step and the fine pass with any coarse row to half a fine step; that a
   U a little off still lands within one step; and each divide's triangle: the corners, U and V, the strip's end, and that
   it holds its own pixel's centre and no other.

   Build: gcc -O2 -std=gnu11 -Wall -Wextra -Werror -Iinclude -Ithird_party/sh4zam/include -Ithird_party/kosmaths/include
              test/quaddiv_test.c third_party/sh4zam/source/sw/shz_xmtrx_sw.c -lm */

#include <stdio.h>
#include <math.h>
#include "sh4der_quaddiv.h"
#include "sh4der_guard.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static uint32_t seed = 12345u;
static float rnd(void) { seed = seed * 1664525u + 1013904223u; return (float)(seed >> 8) * (1.0f / 16777216.0f); }

static void range_pq(void) {
    sh4der_quaddiv_range_t r;
    float p, q, worst = 0.0f;
    unsigned i, bad = 0u;

    CHECK(!sh4der_quaddiv_range(&r, 5.0f, 5.0f) && !sh4der_quaddiv_range(&r, 6.0f, 5.0f));
    CHECK(sh4der_quaddiv_range(&r, -320.0f, 960.0f));
    for (i = 0; i < 100000u; i++) {             /* a screen x: n = f x + 320 z, d = z */
        const float d = 0.5f + 40.0f * rnd(), a = -310.0f + 1260.0f * rnd(), n = (a - 0.0f) * d;
        double t, e;

        if (!sh4der_quaddiv_pq(&r, n, d, &p, &q)) { bad++; continue; }
        t = (double)q / ((double)p + (double)q);
        e = fabs(t - ((double)a + 320.0) / 1280.0);
        if (e > worst) worst = (float)e;
    }
    printf("quaddiv: q / (p + q) against where n / d sits: worst %.2e of the range, %u refused inside it\n", (double)worst, bad);
    CHECK(bad == 0u && worst < 2e-6f);
    /* outside the range, at its edge, and with no depth: refused, p = q = 1 */
    CHECK(!sh4der_quaddiv_pq(&r, 970.0f * 2.0f, 2.0f, &p, &q) && p == 1.0f && q == 1.0f);
    CHECK(!sh4der_quaddiv_pq(&r, -330.0f, 1.0f, &p, &q) && p == 1.0f && q == 1.0f);
    CHECK(!sh4der_quaddiv_pq(&r, -320.0f, 1.0f, &p, &q));
    CHECK(!sh4der_quaddiv_pq(&r, 10.0f, 0.0f, &p, &q) && !sh4der_quaddiv_pq(&r, 10.0f, -3.0f, &p, &q));
    CHECK(sh4der_quaddiv_pq(&r, 955.0f, 1.0f, &p, &q) && p > 0.0f && q > 0.0f);
}

/* the twiddled place of (x, y) in a w x h texture worked out bit by bit, as the chip lays out a texture wider than it is
   tall: squares of h x h side by side, each with y's bits in the even places and x's in the odd */
static unsigned twiddled_(unsigned x, unsigned y, unsigned h) {
    unsigned r = 0u, i;

    for (i = 0; (1u << i) < h; i++) r |= (((y >> i) & 1u) << (2u * i)) | (((x >> i) & 1u) << (2u * i + 1u));
    return (x / h) * h * h + r;
}

static void texture(void) {
    static uint16_t px[SH4DER_QUADDIV_TW * SH4DER_QUADDIV_TH];
    static uint8_t seen[SH4DER_QUADDIV_TW * SH4DER_QUADDIV_TH];
    unsigned row, k, bad = 0u, place = 0u;

    for (row = 0; row < SH4DER_QUADDIV_TH; row++)   /* every texel has its own place, the chip's */
        for (k = 0; k < SH4DER_QUADDIV_TW; k++) {
            const unsigned i = sh4der_quaddiv_index(k, row);

            place += i >= SH4DER_QUADDIV_TW * SH4DER_QUADDIV_TH || seen[i]++ != 0u || i != twiddled_(k, row, SH4DER_QUADDIV_TH);
        }
    CHECK(place == 0u);
    sh4der_quaddiv_texels(px);
    for (row = 0; row < SH4DER_QUADDIV_TH; row++) {
        unsigned distinct = 1u;

        for (k = 0; k < SH4DER_QUADDIV_TW; k++) {
            const uint16_t h = px[sh4der_quaddiv_index(k, row)];
            const unsigned m = 1u << (2u * (row % SH4DER_QUADDIV_ROWS));
            const float mid = ((float)(k / m) + 0.5f) * (float)m / (float)SH4DER_QUADDIV_TW;

            bad += h != px[sh4der_quaddiv_index(k, row % SH4DER_QUADDIV_ROWS)];          /* rows 4 to 7 repeat */
            bad += sh4der_quaddiv_t1(h) != mid;                                         /* the middle of its step */
            if (k) {
                const uint16_t before = px[sh4der_quaddiv_index(k - 1u, row)];

                bad += h < before;
                distinct += h != before;
            }
        }
        bad += distinct != SH4DER_QUADDIV_TW >> (2u * (row % SH4DER_QUADDIV_ROWS));
    }
    CHECK(bad == 0u);
    CHECK(px[0] == 32u && px[sh4der_quaddiv_index(1023u, 0u)] == 65504u && px[sh4der_quaddiv_index(0u, 3u)] == 2048u);
    CHECK(sh4der_quaddiv_index(1u, 0u) == 2u && sh4der_quaddiv_index(0u, 1u) == 1u && sh4der_quaddiv_index(8u, 0u) == 64u);
    CHECK(sh4der_quaddiv_v(0u) == 0.0625f && sh4der_quaddiv_v(3u) == 0.4375f);
}

/* the interpolation at the centre, and the codes the coarse and fine passes write */
static void answers(void) {
    float w1 = 0.0f, w2[SH4DER_QUADDIV_ROWS] = { 0.0f }, w1off = 0.0f, w2off = 0.0f, wu = 0.0f;
    unsigned i, row;

    for (i = 0; i < 200000u; i++) {
        const float p = 0.01f + 50.0f * rnd(), q = 0.01f + 50.0f * rnd();
        const double t = (double)q / ((double)p + (double)q);
        const float u = sh4der_quaddiv_u(p, q, 1.0f, 0.5f);
        const uint16_t hc = sh4der_quaddiv_code((float)t, 1u, 0u), hf = sh4der_quaddiv_code((float)t, SH4DER_QUADDIV_FINE, 0u);
        float e;

        e = (float)fabs((double)u - t);
        if (e > wu) wu = e;
        e = (float)fabs((double)sh4der_quaddiv_t1(hc) - t);
        if (e > w1) w1 = e;
        for (row = 0; row < SH4DER_QUADDIV_ROWS; row++) {
            e = (float)fabs((double)sh4der_quaddiv_t2(sh4der_quaddiv_code((float)t, 1u, row), hf) - t);
            if (e > w2[row]) w2[row] = e;
        }
        /* a U off by a quarter of a coarse step, or by half a fine step: still within one step */
        e = (float)fabs((double)sh4der_quaddiv_t1(sh4der_quaddiv_code((float)t + 0.25f / 1024.0f, 1u, 0u)) - t);
        if (e > w1off) w1off = e;
        e = (float)fabs((double)sh4der_quaddiv_t2(hc, sh4der_quaddiv_code((float)t - 0.5f / 8192.0f, SH4DER_QUADDIV_FINE, 0u)) - t);
        if (e > w2off) w2off = e;
    }
    printf("quaddiv: U at the centre %.1e off q / (p + q); coarse %.2e (half a step %.2e); fine with rows 0..3 %.2e %.2e %.2e %.2e "
           "(half a fine step %.2e); a U a little off: %.2e and %.2e\n", (double)wu, (double)w1, 0.5 / 1024.0,
           (double)w2[0], (double)w2[1], (double)w2[2], (double)w2[3], 0.5 / 8192.0, (double)w1off, (double)w2off);
    CHECK(wu < 1e-6f);
    CHECK(w1 <= 0.5f / 1024.0f + 1e-7f);
    for (row = 0; row < SH4DER_QUADDIV_ROWS; row++) CHECK(w2[row] <= 0.5f / 8192.0f + 1e-7f);
    CHECK(w1off <= 0.75f / 1024.0f + 1e-7f && w2off <= 1.0f / 8192.0f + 1e-7f);
    /* the clamp at the coarse pass's end; the fine pass wraps */
    CHECK(sh4der_quaddiv_code(1.0f, 1u, 0u) == 65504u && sh4der_quaddiv_code(1.0f / 8.0f + 1e-5f, SH4DER_QUADDIV_FINE, 0u) == 32u);
    CHECK(sh4der_quaddiv_t2(0u, 32u) == 0.5f / 8192.0f && sh4der_quaddiv_t2(65504u, 65504u) == 8191.5f / 8192.0f);
}

/* a point strictly inside triangle a b c */
static int inside_(const sh4der_sqsend_rec_t *a, const sh4der_sqsend_rec_t *b, const sh4der_sqsend_rec_t *c, float x, float y) {
    const float e0 = (b->x - a->x) * (y - a->y) - (b->y - a->y) * (x - a->x);
    const float e1 = (c->x - b->x) * (y - b->y) - (c->y - b->y) * (x - b->x);
    const float e2 = (a->x - c->x) * (y - c->y) - (a->y - c->y) * (x - c->x);

    return (e0 > 0.0f && e1 > 0.0f && e2 > 0.0f) || (e0 < 0.0f && e1 < 0.0f && e2 < 0.0f);
}

/* the planes of a triangle's 1/w and U/w at a point, and U there: the chip's interpolation in plain code */
static float u_at_(const sh4der_sqsend_rec_t *r, float x, float y) {
    const double ax = r[0].x, ay = r[0].y, bx = r[1].x - ax, by = r[1].y - ay, cx = r[2].x - ax, cy = r[2].y - ay;
    const double det = bx * cy - by * cx, px = x - ax, py = y - ay;
    const double s = (px * cy - py * cx) / det, t = (bx * py - by * px) / det;   /* weights of corners 1 and 2 */
    const double w = (1.0 - s - t) * r[0].z + s * r[1].z + t * r[2].z;
    const double uw = (1.0 - s - t) * r[0].u * r[0].z + s * r[1].u * r[1].z + t * r[2].u * r[2].z;

    return (float)(uw / w);
}

static void tris(void) {
    sh4der_sqsend_rec_t r[3];
    int dx, dy, other = 0;

    sh4der_quaddiv_tri(r, 5.0f, 7.0f, SH4DER_QUADDIV_FINE, 2u);
    sh4der_quaddiv_set(r, 3.0f, 11.0f);
    CHECK(r[0].flags == 0xe0000000u && r[1].flags == 0xe0000000u && r[2].flags == 0xf0000000u);
    CHECK(r[0].x == 5.0f && r[0].y == 7.0f && r[1].x == 5.0f && r[1].y == 8.0f && r[2].x == 6.0f && r[2].y == 7.5f);
    CHECK(r[0].u == 0.0f && r[1].u == 0.0f && r[2].u == 8.0f && r[0].v == sh4der_quaddiv_v(2u) && r[2].v == r[0].v);
    CHECK(r[0].z == 3.0f && r[1].z == 3.0f && r[2].z == 11.0f && r[0].argb == 0xffffffffu);
    CHECK(sh4der_tri_area_px_ok(r[0].x, r[0].y, r[1].x, r[1].y, r[2].x, r[2].y, SH4DER_GUARD_MIN_AREA2_PX));
    for (dy = -1; dy <= 1; dy++)
        for (dx = -1; dx <= 1; dx++)
            if (dx || dy) other += inside_(&r[0], &r[1], &r[2], 5.5f + (float)dx, 7.5f + (float)dy);
    CHECK(inside_(&r[0], &r[1], &r[2], 5.5f, 7.5f) && other == 0);
    /* at the centre the triangle's planes give the quad's U: 8 x 11 / (3 + 11) */
    CHECK(fabsf(u_at_(r, 5.5f, 7.5f) - sh4der_quaddiv_u(3.0f, 11.0f, 8.0f, 0.5f)) < 1e-5f);
    CHECK(fabsf(u_at_(r, 5.5f, 7.2f) - u_at_(r, 5.5f, 7.8f)) < 1e-5f);              /* U does not change down the pixel */
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    range_pq();
    texture();
    answers();
    tris();
    if (fails) { fprintf(stderr, "quaddiv_test: %d failed\n", fails); return 1; }
    printf("quaddiv_test: ok\n");
    return 0;
}
