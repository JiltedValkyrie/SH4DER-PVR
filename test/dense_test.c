/* SH4DER-PVR: host test of the dense mesh byte counts and budget (sh4der_dense.h)

   test/dense_test.c
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.

   Checks, with worked answers: the bytes of single strips against the piece rule (12 header
   bytes a piece, the piece's triangles plus two vertices), the 34, 28.7 and 23.3 bytes a
   triangle of long strips in the three vertex sizes, a strip list summed, bad lists refused,
   the clipping path's worst case, and the budget's take and refusal. */

#include <stdio.h>
#include "sh4der_dense.h"

static int fails;

#define CHECK(c)                                                                                \
    do {                                                                                        \
        if (!(c)) {                                                                             \
            printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c);                                 \
            fails++;                                                                            \
        }                                                                                       \
    } while (0)

#define TEX   SH4DER_DENSE_VTX_TEXTURED
#define UV16  SH4DER_DENSE_VTX_UV16
#define PLAIN SH4DER_DENSE_VTX_PLAIN
#define COUNT_OF(a) ((uint32_t)(sizeof(a) / sizeof((a)[0])))

static void test_single_strips(void) {
    /* Too short to draw anything. */
    CHECK(sh4der_dense_strip_bytes(0u, TEX) == 0u);
    CHECK(sh4der_dense_strip_bytes(2u, TEX) == 0u);
    /* One triangle: one piece of 3 vertices, 12 + 3 x 24. */
    CHECK(sh4der_dense_strip_bytes(3u, TEX) == 84u);
    /* Six triangles: still one piece, 12 + 8 x 24. */
    CHECK(sh4der_dense_strip_bytes(8u, TEX) == 204u);
    /* Seven triangles: pieces of 6 and 1, 2 x 12 + (7 + 4) x 24. */
    CHECK(sh4der_dense_strip_bytes(9u, TEX) == 288u);
    /* Twelve triangles: two full pieces, 2 x 204. */
    CHECK(sh4der_dense_strip_bytes(14u, TEX) == 408u);
}

static void test_long_strip_rates(void) {
    /* 600 triangles, 100 full pieces: bytes a triangle times 600. */
    CHECK(sh4der_dense_strip_bytes(602u, TEX) == 34u * 600u);
    CHECK(sh4der_dense_strip_bytes(602u, UV16) == 172u * 100u);
    CHECK(sh4der_dense_strip_bytes(602u, PLAIN) == 140u * 100u);
}

static void test_lists(void) {
    /* Strips of 3, 8 and 9 vertices: 84 + 204 + 288. */
    static const uint16_t list[] = {
        3u, 0u, 1u, 2u,
        8u, 0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u,
        9u, 0u, 1u, 2u, 3u, 4u, 5u, 6u, 7u, 8u
    };
    static const uint16_t too_short[] = { 2u, 0u, 1u };
    static const uint16_t runs_past[] = { 3u, 0u, 1u, 2u, 5u, 0u, 1u };
    /* The first strip's count and two of its three indices. */
    const uint32_t cut_len = 3u;

    CHECK(sh4der_dense_strips_bytes(list, COUNT_OF(list), TEX) == 84u + 204u + 288u);
    CHECK(sh4der_dense_strips_bytes(list, 0u, TEX) == 0u);
    CHECK(sh4der_dense_strips_bytes(too_short, COUNT_OF(too_short), TEX) == SH4DER_DENSE_BAD);
    CHECK(sh4der_dense_strips_bytes(runs_past, COUNT_OF(runs_past), TEX) == SH4DER_DENSE_BAD);
    /* A list cut short in the middle of its first strip. */
    CHECK(sh4der_dense_strips_bytes(list, cut_len, TEX) == SH4DER_DENSE_BAD);
}

static void test_clip(void) {
    /* Each triangle as two pieces of 3 vertices: 2 x (12 + 3 x 24) = 168. */
    CHECK(sh4der_dense_clip_bytes(1u, TEX) == 168u);
    CHECK(sh4der_dense_clip_bytes(254u, TEX) == 168u * 254u);
    CHECK(sh4der_dense_clip_bytes(0u, TEX) == 0u);
    CHECK(sh4der_dense_clip_bytes(0xffffffffu, TEX) == SH4DER_DENSE_BAD);
}

static void test_budget(void) {
    sh4der_dense_budget_t b;

    sh4der_dense_budget_start(&b, 1000u, 200u);
    CHECK(b.left == 800u);
    CHECK(sh4der_dense_budget_take(&b, 500u) == 1);
    CHECK(b.left == 300u);
    CHECK(sh4der_dense_budget_take(&b, 301u) == 0);
    CHECK(b.left == 300u);
    CHECK(sh4der_dense_budget_take(&b, 300u) == 1);
    CHECK(b.left == 0u);
    CHECK(sh4der_dense_budget_take(&b, SH4DER_DENSE_BAD) == 0);
    /* A reserve larger than the buffer leaves nothing. */
    sh4der_dense_budget_start(&b, 100u, 200u);
    CHECK(b.left == 0u);
    CHECK(sh4der_dense_budget_take(&b, 0u) == 1);
    CHECK(sh4der_dense_budget_take(&b, 1u) == 0);
}

int main(void) {
    test_single_strips();
    test_long_strip_rates();
    test_lists();
    test_clip();
    test_budget();
    if (fails) {
        printf("dense_test: %d failed\n", fails);
        return 1;
    }
    printf("dense_test: all passed\n");
    return 0;
}
