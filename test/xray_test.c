/* SH4DER-PVR: xray test

   test/xray_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.

   Host check of include/sh4der_xray.h: the eight depth compares; a bad picture is refused; the order rule (the scene, the
   hidden layer with LESS and no write, then the model) shows the hidden layer only where the scene covers the model, and the
   wrong order (the model first) shows it everywhere; a hidden layer never writes depth; two triangles cover the whole picture
   and a triangle with no area draws nothing; the sample point follows the scale and the offset; a strip of PVR records is
   drawn as its triangles; the picture compare tells an edge from a real difference.
*/

#include <stdio.h>
#include <string.h>
#include "../include/sh4der_xray.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

#define W 32u
#define H 32u
#define BG_Z 0.0001f

enum { ID_BG, ID_WALL, ID_HIDDEN, ID_MODEL };

static uint16_t ids[W * H], ids2[W * H];
static float    zs[W * H];

/* a screen rectangle at one depth, as two triangles */
static unsigned rect(sh4der_xray_buf_t *b, float x0, float y0, float x1, float y1, float z, int cmp, int write, uint16_t id) {
    const float a[3] = { x0, y0, z }, p[3] = { x1, y0, z }, c[3] = { x0, y1, z }, d[3] = { x1, y1, z };

    return sh4der_xray_tri(b, a, p, c, cmp, write, id) + sh4der_xray_tri(b, p, d, c, cmp, write, id);
}

static unsigned count(uint16_t id) {
    unsigned i, n = 0;

    for (i = 0; i < W * H; i++) n += ids[i] == id;
    return n;
}

static void compares(void) {
    CHECK(!sh4der_xray_pass(SH4DER_XRAY_CMP_NEVER, 1.0f, 0.0f));
    CHECK(sh4der_xray_pass(SH4DER_XRAY_CMP_LESS, 0.2f, 0.5f) && !sh4der_xray_pass(SH4DER_XRAY_CMP_LESS, 0.5f, 0.5f));
    CHECK(sh4der_xray_pass(SH4DER_XRAY_CMP_EQUAL, 0.5f, 0.5f) && !sh4der_xray_pass(SH4DER_XRAY_CMP_EQUAL, 0.4f, 0.5f));
    CHECK(sh4der_xray_pass(SH4DER_XRAY_CMP_LEQUAL, 0.5f, 0.5f) && !sh4der_xray_pass(SH4DER_XRAY_CMP_LEQUAL, 0.6f, 0.5f));
    CHECK(sh4der_xray_pass(SH4DER_XRAY_CMP_GREATER, 0.6f, 0.5f) && !sh4der_xray_pass(SH4DER_XRAY_CMP_GREATER, 0.5f, 0.5f));
    CHECK(sh4der_xray_pass(SH4DER_XRAY_CMP_NOTEQUAL, 0.6f, 0.5f) && !sh4der_xray_pass(SH4DER_XRAY_CMP_NOTEQUAL, 0.5f, 0.5f));
    CHECK(sh4der_xray_pass(SH4DER_XRAY_CMP_GEQUAL, 0.5f, 0.5f) && !sh4der_xray_pass(SH4DER_XRAY_CMP_GEQUAL, 0.4f, 0.5f));
    CHECK(sh4der_xray_pass(SH4DER_XRAY_CMP_ALWAYS, 0.0f, 1.0f));
    CHECK(!sh4der_xray_pass(8, 1.0f, 0.0f) && !sh4der_xray_pass(-1, 1.0f, 0.0f));
}

static void refusals(void) {
    sh4der_xray_buf_t b;

    memset(&b, 0x5a, sizeof b);
    CHECK(!sh4der_xray_buf_init(&b, NULL, zs, W, H, 1.0f, 0.5f));
    CHECK(!sh4der_xray_buf_init(&b, ids, NULL, W, H, 1.0f, 0.5f));
    CHECK(!sh4der_xray_buf_init(&b, ids, zs, 0, H, 1.0f, 0.5f));
    CHECK(!sh4der_xray_buf_init(&b, ids, zs, W, H, 0.0f, 0.5f));
    CHECK(b.w == 0x5a5a5a5au);
    CHECK(sh4der_xray_buf_init(&b, ids, zs, W, H, 1.0f, 0.5f));
}

/* the wall covers the left half; the model (depth 0.3) and its hidden layer (0.25, inside it) span the middle band */
static void order(int right) {
    sh4der_xray_buf_t b;
    unsigned i, j;

    sh4der_xray_buf_init(&b, ids, zs, W, H, 1.0f, 0.5f);
    sh4der_xray_clear(&b, BG_Z, ID_BG);
    rect(&b, 0, 0, 16, 32, 0.5f, SH4DER_XRAY_CMP_GREATER, 1, ID_WALL);
    if (!right) rect(&b, 4, 8, 28, 24, 0.3f, SH4DER_XRAY_CMP_GREATER, 1, ID_MODEL);
    rect(&b, 6, 10, 26, 22, 0.25f, SH4DER_XRAY_CMP_LESS, 0, ID_HIDDEN);
    if (right) rect(&b, 4, 8, 28, 24, 0.3f, SH4DER_XRAY_CMP_GREATER, 1, ID_MODEL);
    for (j = 10; j < 22; j++)
        for (i = 6; i < 26; i++) {
            const uint16_t want = i < 16 ? ID_HIDDEN : right ? ID_MODEL : ID_HIDDEN;

            CHECK(ids[j * W + i] == want);
        }
    for (i = 0; i < W * H; i++) CHECK(zs[i] != 0.25f);           /* the hidden layer never wrote depth */
    CHECK(ids[2 * W + 2] == ID_WALL && ids[2 * W + 20] == ID_BG);
    CHECK(count(ID_MODEL) == (right ? 12u * 16u : 12u * 16u - 10u * 12u));   /* the model's part right of the wall, less the hidden layer when it came first */
}

/* the open background never shows a hidden layer: nothing nearer than it is there */
static void open_ground(void) {
    sh4der_xray_buf_t b;

    sh4der_xray_buf_init(&b, ids, zs, W, H, 1.0f, 0.5f);
    sh4der_xray_clear(&b, BG_Z, ID_BG);
    CHECK(rect(&b, 0, 0, 32, 32, 0.25f, SH4DER_XRAY_CMP_LESS, 0, ID_HIDDEN) == 0u);
    CHECK(count(ID_BG) == W * H);
}

static void cover(void) {
    sh4der_xray_buf_t b;
    const float a[3] = { 5, 5, 0.5f }, p[3] = { 20, 20, 0.5f }, c[3] = { 35, 35, 0.5f };
    const float far1[3] = { -100, -100, 0.5f }, far2[3] = { 400, -100, 0.5f }, far3[3] = { -100, 400, 0.5f };

    sh4der_xray_buf_init(&b, ids, zs, W, H, 1.0f, 0.5f);
    sh4der_xray_clear(&b, BG_Z, ID_BG);
    CHECK(rect(&b, 0, 0, 32, 32, 0.5f, SH4DER_XRAY_CMP_GREATER, 1, ID_WALL) == W * H);
    CHECK(sh4der_xray_tri(&b, a, p, c, SH4DER_XRAY_CMP_ALWAYS, 1, ID_MODEL) == 0u);   /* no area */
    sh4der_xray_clear(&b, BG_Z, ID_BG);
    CHECK(sh4der_xray_tri(&b, far1, far2, far3, SH4DER_XRAY_CMP_GREATER, 1, ID_WALL) == W * H);   /* clipped to the picture */
    sh4der_xray_clear(&b, BG_Z, ID_BG);
    CHECK(sh4der_xray_tri(&b, far1, far3, far2, SH4DER_XRAY_CMP_GREATER, 1, ID_WALL) == W * H);   /* the other winding */
}

/* sample (i, j) sits at ((i + off) x scale, (j + off) x scale) */
static void samples(void) {
    sh4der_xray_buf_t b;

    sh4der_xray_buf_init(&b, ids, zs, W, H, 1.0f, 0.5f);
    sh4der_xray_clear(&b, BG_Z, ID_BG);
    CHECK(rect(&b, 0.0f, 0.0f, 1.0f, 1.0f, 0.5f, SH4DER_XRAY_CMP_GREATER, 1, ID_WALL) == 1u);
    sh4der_xray_clear(&b, BG_Z, ID_BG);
    CHECK(rect(&b, 0.6f, 0.0f, 1.4f, 1.0f, 0.5f, SH4DER_XRAY_CMP_GREATER, 1, ID_WALL) == 0u);   /* misses the centre at 0.5 */
    sh4der_xray_buf_init(&b, ids, zs, W, H, 1.0f, 0.0f);
    sh4der_xray_clear(&b, BG_Z, ID_BG);
    CHECK(rect(&b, 0.6f, 0.0f, 1.4f, 0.5f, 0.5f, SH4DER_XRAY_CMP_GREATER, 1, ID_WALL) == 1u);   /* the corner sample (1, 0) */
    sh4der_xray_buf_init(&b, ids, zs, W / 2u, H / 2u, 2.0f, 0.5f);
    sh4der_xray_clear(&b, BG_Z, ID_BG);
    CHECK(rect(&b, 0.0f, 0.0f, 2.0f, 2.0f, 0.5f, SH4DER_XRAY_CMP_GREATER, 1, ID_WALL) == 1u);   /* one sample at (1, 1) */
}

/* a strip of 32-byte records: x, y, z at words 1 .. 3 */
static void strip(void) {
    sh4der_xray_buf_t b;
    float rec[4][8];

    memset(rec, 0, sizeof rec);
    rec[0][1] = 0;  rec[0][2] = 0;  rec[0][3] = 0.5f;
    rec[1][1] = 32; rec[1][2] = 0;  rec[1][3] = 0.5f;
    rec[2][1] = 0;  rec[2][2] = 32; rec[2][3] = 0.5f;
    rec[3][1] = 32; rec[3][2] = 32; rec[3][3] = 0.5f;
    sh4der_xray_buf_init(&b, ids, zs, W, H, 1.0f, 0.5f);
    sh4der_xray_clear(&b, BG_Z, ID_BG);
    CHECK(sh4der_xray_strip(&b, &rec[0][1], 8, 4, SH4DER_XRAY_CMP_GREATER, 1, ID_WALL) >= W * H);
    CHECK(count(ID_WALL) == W * H);
    CHECK(sh4der_xray_strip(&b, &rec[0][1], 8, 2, SH4DER_XRAY_CMP_ALWAYS, 1, ID_MODEL) == 0u);
}

static void diff(void) {
    unsigned d = 99, e = 99, i;

    memset(ids, 0, sizeof ids);
    memset(ids2, 0, sizeof ids2);
    sh4der_xray_diff(ids, ids2, W, H, &d, &e);
    CHECK(d == 0u && e == 0u);
    for (i = 0; i < W * H; i++) { ids[i] = (i % W) < 16u ? 1u : 0u; ids2[i] = (i % W) < 17u ? 1u : 0u; }
    sh4der_xray_diff(ids, ids2, W, H, &d, &e);
    CHECK(d == 0u && e == H);                                    /* an edge one column over: all edge */
    memcpy(ids2, ids, sizeof ids);
    ids2[10 * W + 24] = 3u;                                       /* one wrong sample in the open */
    sh4der_xray_diff(ids, ids2, W, H, &d, &e);
    CHECK(d == 0u && e == 1u);                                    /* a lone sample makes its own edge in the other picture */
    for (i = 0; i < 9u; i++) ids2[(9u + i / 3u) * W + 23u + i % 3u] = 3u;   /* a 3 x 3 patch: its middle is a real difference */
    sh4der_xray_diff(ids, ids2, W, H, &d, &e);
    CHECK(d == 1u && e == 8u);
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    compares();
    refusals();
    order(1);
    order(0);
    open_ground();
    cover();
    samples();
    strip();
    diff();
    if (fails) { fprintf(stderr, "xray_test: %d failed\n", fails); return 1; }
    printf("xray_test: ok\n");
    return 0;
}
