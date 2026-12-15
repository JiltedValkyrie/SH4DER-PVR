/* SH4DER-PVR: host test of include/sh4der_negative.h (film negatives)

   test/negative_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.
   Needs: SH4ZAM

   Checks the blend factors, that the full layer gives exactly 255 - d for every byte, that the fade runs from the
   picture to its negative through grey, that a one-channel layer keeps the other two, the colour-negative examples of
   the research page, the frame's pack, each look's colour and blend, and the iris's records.

   Build: gcc -O2 -std=gnu11 -Wall -Wextra -Werror -Iinclude -Ithird_party/sh4zam/include -Ithird_party/kosmaths/include
              test/negative_test.c third_party/sh4zam/source/sw/shz_xmtrx_sw.c -lm */

#include <stdio.h>
#include <math.h>
#include "sh4der_negative.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static void blend(void) {
    unsigned c, d, bad = 0u, over = 0u, back = 0u;

    CHECK(sh4der_negative_k(255u, 0) == 256u && sh4der_negative_k(255u, 1) == 0u);
    CHECK(sh4der_negative_k(0u, 1) == 256u && sh4der_negative_k(100u, 1) == 156u && sh4der_negative_k(254u, 0) == 254u);
    for (d = 0; d < 256u; d++) {
        bad += sh4der_negative_channel(255u, d, 0) != 255u - d;             /* the full layer */
        bad += sh4der_negative_channel(255u, d, 1) != 255u - d;             /* a channel's own layer, the fade at 1 */
        bad += sh4der_negative_channel(0u, d, 1) != d;                      /* the kept channels, the fade at 0 */
        bad += sh4der_negative_channel(0u, d, 0) != 0u;
        for (c = 0; c < 256u; c++) {
            over += sh4der_negative_channel(c, d, 1) > 255u || sh4der_negative_channel(c, d, 0) > 255u;
            /* twice inverted by the full layer: back where it started */
            back += sh4der_negative_channel(255u, sh4der_negative_channel(255u, d, 0), 0) != d;
        }
    }
    CHECK(bad == 0u && over == 0u && back == 0u);
    /* half way every pixel is grey: 128 over black, 127 over white */
    CHECK(sh4der_negative_channel(128u, 0u, 1) == 128u && sh4der_negative_channel(128u, 255u, 1) == 127u);
    /* the research page's colour-negative examples */
    CHECK(sh4der_negative_rgb(SH4DER_NEGATIVE_ORANGE, 0x2864b4u, 0) == 0xd75d16u);   /* water (40, 100, 180) -> (215, 93, 22) */
    CHECK(sh4der_negative_rgb(SH4DER_NEGATIVE_ORANGE, 0xc8e6ffu, 0) == 0x370f00u);   /* sky (200, 230, 255) -> (55, 15, 0) */
    CHECK(sh4der_negative_rgb(0xff0000u, 0x2864b4u, 1) == 0xd764b4u);                /* red only */
    CHECK(sh4der_negative_565(0xffffffu) == 0xffffu && sh4der_negative_565(0x070307u) == 0x0000u && sh4der_negative_565(0x0804f8u) == 0x083fu);
}

static void looks(void) {
    unsigned l;

    CHECK(sh4der_negative_argb(SH4DER_NEGATIVE_FULL, 0.3f, 0u) == 0xffffffffu);
    CHECK(sh4der_negative_argb(SH4DER_NEGATIVE_FADE, 0.5f, 0u) == 0xff808080u);
    CHECK(sh4der_negative_argb(SH4DER_NEGATIVE_FADE, 2.0f, 0u) == 0xffffffffu);
    CHECK(sh4der_negative_argb(SH4DER_NEGATIVE_GREEN, 0.0f, 0u) == 0xff00ff00u);
    CHECK(sh4der_negative_argb(SH4DER_NEGATIVE_MASK, 0.0f, SH4DER_NEGATIVE_SEPIA) == (0xff000000u | SH4DER_NEGATIVE_SEPIA));
    for (l = 0; l < SH4DER_NEGATIVE_LOOKS; l++)
        CHECK(sh4der_negative_mixes(l) == (l != SH4DER_NEGATIVE_FULL && l != SH4DER_NEGATIVE_MASK));
}

static void iris(void) {
    sh4der_sqsend_rec_t r[SH4DER_NEGATIVE_SIDES_MAX];
    unsigned n, i;

    CHECK(sh4der_negative_iris(r, 2u, 0.0f, 0.0f, 5.0f, 1.0f, 0u) == 0u);
    CHECK(sh4der_negative_iris(r, SH4DER_NEGATIVE_SIDES_MAX + 1u, 0.0f, 0.0f, 5.0f, 1.0f, 0u) == 0u);
    CHECK(sh4der_negative_iris(r, 8u, 0.0f, 0.0f, 0.0f, 1.0f, 0u) == 0u);
    for (n = 3u; n <= SH4DER_NEGATIVE_SIDES_MAX; n++) {
        const float want = 0.5f * (float)n * 100.0f * sinf(2.0f * 3.14159265f / (float)n);
        float area = 0.0f;
        unsigned bad = 0u;

        CHECK(sh4der_negative_iris(r, n, 320.0f, 240.0f, 10.0f, 2.0f, 0xffffffffu) == n);
        for (i = 0; i < n; i++) {
            const float dx = r[i].x - 320.0f, dy = r[i].y - 240.0f;

            bad += fabsf(sqrtf(dx * dx + dy * dy) - 10.0f) > 1e-3f || r[i].z != 2.0f || r[i].argb != 0xffffffffu;
            bad += r[i].flags != (i + 1u == n ? 0xf0000000u : 0xe0000000u);
            if (i >= 2u)
                area += 0.5f * fabsf((r[i - 1u].x - r[i - 2u].x) * (r[i].y - r[i - 2u].y) - (r[i].x - r[i - 2u].x) * (r[i - 1u].y - r[i - 2u].y));
        }
        CHECK(bad == 0u);
        CHECK(fabsf(area - want) < 1e-2f * want);   /* the strip's triangles cover the polygon once */
    }
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    blend();
    looks();
    iris();
    if (fails) { fprintf(stderr, "negative_test: %d failed\n", fails); return 1; }
    printf("negative_test: ok\n");
    return 0;
}
