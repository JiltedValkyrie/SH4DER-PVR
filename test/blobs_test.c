/* SH4DER-PVR: blobs test

   test/blobs_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.

   Host check of include/sh4der_blobs.h: the texture's indices (full in the middle, 0 in the corners, the same on every
   side); each curve rises from 0 to 255 and never falls, and the stepped one has seven levels; the palette entry's
   layout; a quad's records; one blob's filtered alpha against the curve it stands for, all across it (the texel centres
   and the half-texel offset right); how far a lone blob reaches; two blobs that join in the gap although neither
   reaches it alone; the sum held at 255; the band round the threshold.
*/

#include <stdio.h>
#include "../include/sh4der_blobs.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
#define NEAR(a, b, e) (sh4der_abs_((a) - (b)) <= (e))

#define S SH4DER_BLOBS_TEX

static uint8_t idx[S * S], lv[SH4DER_BLOBS_CURVES][256];

static void texels(void) {
    unsigned i, j;

    sh4der_blobs_texels(idx, S);
    CHECK(idx[(S / 2u) * S + S / 2u] == 255u && idx[(S / 2u - 1u) * S + S / 2u - 1u] == 255u);
    CHECK(idx[0] == 0u && idx[S - 1u] == 0u && idx[(S - 1u) * S] == 0u && idx[S * S - 1u] == 0u);
    for (j = 0; j < S; j++)
        for (i = 0; i < S; i++) {
            CHECK(idx[j * S + i] == idx[j * S + (S - 1u - i)]);
            CHECK(idx[j * S + i] == idx[i * S + j]);
        }
}

static void curves(void) {
    unsigned c, k, levels;

    for (c = 0; c < SH4DER_BLOBS_CURVES; c++) {
        levels = 1u;
        for (k = 0; k < 256u; k++) {
            lv[c][k] = sh4der_blobs_curve(k, c);
            if (k) { CHECK(lv[c][k] >= lv[c][k - 1u]); levels += lv[c][k] != lv[c][k - 1u]; }
        }
        CHECK(lv[c][0] == 0u && lv[c][255] == 255u);
        if (c == SH4DER_BLOBS_STEPS) CHECK(levels == 7u);
    }
    CHECK(sh4der_blobs_pal_entry(255u, SH4DER_BLOBS_SMOOTH) == 0xffffffffu);
    CHECK(sh4der_blobs_pal_entry(128u, SH4DER_BLOBS_LINEAR) == 0x80808080u);
    CHECK(sh4der_blobs_pal_entry(0u, SH4DER_BLOBS_SHARP) == 0u);
}

static void quad(void) {
    const sh4der_blobs_t b = { 100.0f, 60.0f, 20.0f, 0xa0ff8000u };
    sh4der_sqsend_rec_t r[4];
    unsigned i;

    sh4der_blobs_quad(r, &b, 1.0f);
    for (i = 0; i < 4u; i++) CHECK(r[i].flags == (i == 3u ? 0xf0000000u : 0xe0000000u) && r[i].argb == b.argb && r[i].z == 1.0f);
    CHECK(r[0].x == 80.0f && r[0].y == 40.0f && r[3].x == 120.0f && r[3].y == 80.0f);
    CHECK(r[1].u == 1.0f && r[1].v == 0.0f && r[2].u == 0.0f && r[2].v == 1.0f);
}

/* one blob's filtered alpha against the smooth curve it stands for, (1 - r^2)^2 x strength, at every pixel */
static void one(void) {
    const sh4der_blobs_t b = { 64.0f, 64.0f, 40.0f, 0xa0ffffffu };
    unsigned x, y, n = 0;
    float worst = 0.0f;

    for (y = 0; y < 128u; y++)
        for (x = 0; x < 128u; x++) {
            const float px = (float)x + 0.5f, py = (float)y + 0.5f;
            const float r2 = ((px - b.x) * (px - b.x) + (py - b.y) * (py - b.y)) / (b.r * b.r);
            const float want = 160.0f * sh4der_sat_(1.0f - r2) * sh4der_sat_(1.0f - r2);
            const float got = sh4der_blobs_at(idx, S, lv[SH4DER_BLOBS_SMOOTH], &b, px, py);

            if (sh4der_abs_(got - want) > worst) worst = sh4der_abs_(got - want);
            n += got > 0.0f;
        }
    printf("blobs: one blob against (1 - r^2)^2 x 160 over %u pixels: worst %.2f levels\n", n, (double)worst);
    CHECK(worst < 3.0f && n > 4000u);
    CHECK(sh4der_blobs_at(idx, S, lv[SH4DER_BLOBS_SMOOTH], &b, 24.5f, 64.5f) <= 0.0f);   /* just outside the quad */
    CHECK(sh4der_blobs_at(idx, S, lv[SH4DER_BLOBS_SMOOTH], &b, 104.5f, 64.5f) <= 0.0f);
}

static void reach_and_join(void) {
    const float reach = sh4der_blobs_reach(lv[SH4DER_BLOBS_SMOOTH], SH4DER_BLOBS_STRENGTH, SH4DER_BLOBS_THRESHOLD);
    const float rim = sh4der_blobs_reach(lv[SH4DER_BLOBS_SMOOTH], SH4DER_BLOBS_STRENGTH, SH4DER_BLOBS_RIM);
    sh4der_blobs_t b[3] = { { 100.0f, 100.0f, 48.0f, 0xa0c03c08u }, { 100.0f, 100.0f, 48.0f, 0xa0c03c08u }, { 100.0f, 100.0f, 48.0f, 0xa0c03c08u } };
    float rgb[3], s;
    unsigned count, gap, joined_at = 0u;
    int unsure;

    printf("blobs: a lone blob of %u crosses %u at %.3f of its half side, %u at %.3f\n", SH4DER_BLOBS_STRENGTH,
           SH4DER_BLOBS_THRESHOLD, (double)reach, SH4DER_BLOBS_RIM, (double)rim);
    CHECK(NEAR(reach, 0.325f, 0.02f) && rim > reach + 0.1f);
    CHECK(sh4der_blobs_reach(lv[SH4DER_BLOBS_SMOOTH], 100u, 128u) == 0.0f);

    /* two blobs moved apart: the gap's middle is on while neither blob reaches it alone */
    for (gap = 10u; gap < 80u; gap++) {
        b[0].x = 100.0f - 0.5f * (float)gap;
        b[1].x = 100.0f + 0.5f * (float)gap;
        s = sh4der_blobs_sum(idx, S, lv[SH4DER_BLOBS_SMOOTH], b, 2u, 100.5f, 100.5f, &count, NULL);
        if (s >= (float)SH4DER_BLOBS_THRESHOLD) joined_at = gap;
    }
    printf("blobs: two blobs of half side 48 join up to %u pixels apart; alone each reaches %.1f\n", joined_at, (double)(reach * 48.0f));
    CHECK((float)joined_at * 0.5f > reach * 48.0f + 4.0f);

    /* three on one spot: the sum and the colours held at 255 */
    b[0].x = b[1].x = 100.0f;
    s = sh4der_blobs_sum(idx, S, lv[SH4DER_BLOBS_SMOOTH], b, 3u, 100.5f, 100.5f, &count, rgb);
    CHECK(s == 255.0f && count == 3u);
    CHECK(rgb[0] == 255.0f && NEAR(rgb[1], 180.0f, 2.0f) && NEAR(rgb[2], 24.0f, 1.0f));

    CHECK(sh4der_blobs_bit(128.0f, 1u, 128u, &unsure) == 1 && unsure);
    CHECK(sh4der_blobs_bit(127.0f, 0u, 128u, &unsure) == 0 && unsure);
    CHECK(sh4der_blobs_bit(140.0f, 2u, 128u, &unsure) == 1 && !unsure);
    CHECK(sh4der_blobs_bit(100.0f, 2u, 128u, &unsure) == 0 && !unsure);
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    texels();
    curves();
    quad();
    one();
    reach_and_join();
    if (fails) { fprintf(stderr, "blobs_test: %d failed\n", fails); return 1; }
    printf("blobs_test: ok\n");
    return 0;
}
