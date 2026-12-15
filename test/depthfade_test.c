/* SH4DER-PVR: host test of include/sh4der_depthfade.h (the depth code, the bump unit's level, the fade a pixel gets,
   a halo's values), on SH4ZAM's software back end.

   test/depthfade_test.c
   Copyright (c) 2026 Jilted Valkyrie
   See ../LICENSE.

   make test runs it. */

#include <math.h>
#include <stddef.h>
#include <stdio.h>

#include "sh4der_depthfade.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    sh4der_depthfade_halo_t h;
    unsigned d, last;
    float b;

    /* the code: 256 a turn, comes round */
    CHECK(sh4der_depthfade_code(0.0f) == 0u && sh4der_depthfade_code(SH4DER_DEPTHFADE_TURN * 0.5f) == 128u && sh4der_depthfade_code(SH4DER_DEPTHFADE_TURN * 3.25f) == 64u);
    CHECK(sh4der_depthfade_code(SH4DER_DEPTHFADE_TURN * 7.0f + 0.0001f) == 0u && sh4der_depthfade_code(SH4DER_DEPTHFADE_TURN - 0.0001f) == 255u);
    CHECK(sh4der_depthfade_diff(3u, 250u) == 9 && sh4der_depthfade_diff(250u, 3u) == -9 && sh4der_depthfade_diff(128u, 0u) == -128 && sh4der_depthfade_diff(5u, 5u) == 0);
    CHECK(sh4der_depthfade_q(SH4DER_DEPTHFADE_TURN * 0.5f) == 192u && sh4der_depthfade_q(SH4DER_DEPTHFADE_TURN * 0.875f) == 32u);

    /* the level: the bump unit's cosine with K1 128 / K3 127; with 0 / 255 the lower half is 0 */
    CHECK(sh4der_depthfade_level(128u, 127u, 0u) == 255u && sh4der_depthfade_level(128u, 127u, 64u) == 128u && sh4der_depthfade_level(128u, 127u, 128u) == 1u && sh4der_depthfade_level(128u, 127u, 192u) == 128u);
    CHECK(sh4der_depthfade_level(0u, 255u, 0u) == 255u && sh4der_depthfade_level(0u, 255u, 64u) == 0u && sh4der_depthfade_level(0u, 255u, 128u) == 0u && sh4der_depthfade_level(0u, 255u, 191u) == 0u && sh4der_depthfade_level(0u, 255u, 224u) == 180u);

    /* the fade: 0 at the halo, rising over SH4DER_DEPTHFADE_FADE, full at it; in front nothing */
    for (b = 3.7f; b < 9.0f; b += 1.13f) {
        CHECK(sh4der_depthfade_alpha(b, 0.0f, 1) <= 4u);
        CHECK(sh4der_depthfade_alpha(b, -0.05f, 1) == 0u && sh4der_depthfade_alpha(b, -2.0f, 0) == 0u);
        for (d = 0, last = 0; d <= 60u; d++) {          /* never falls on the way up (a code's step either way allowed) */
            const unsigned a = sh4der_depthfade_alpha(b, SH4DER_DEPTHFADE_FADE * (float)d / 64.0f, 1);

            CHECK(a + 8u >= last);
            if (a > last) last = a;
        }
        CHECK(sh4der_depthfade_alpha(b, SH4DER_DEPTHFADE_FADE * 0.98f, 1) >= 250u);
        CHECK(sh4der_depthfade_alpha(b, SH4DER_DEPTHFADE_FADE * 0.5f, 1) > 150u && sh4der_depthfade_alpha(b, SH4DER_DEPTHFADE_FADE * 0.5f, 1) < 210u);   /* sin 45 degrees: 180 */
        CHECK(sh4der_depthfade_alpha(b, SH4DER_DEPTHFADE_FADE * 1.5f, 1) == 255u && sh4der_depthfade_alpha(b, 7.77f, 1) == 255u);
        /* without the far quad the level comes down again and is 0 over the turn's other half */
        CHECK(sh4der_depthfade_alpha(b, SH4DER_DEPTHFADE_FADE * 1.5f, 0) < 210u);
        CHECK(sh4der_depthfade_alpha(b, SH4DER_DEPTHFADE_FADE * 2.5f, 0) == 0u && sh4der_depthfade_alpha(b, SH4DER_DEPTHFADE_FADE * 3.5f, 0) == 0u);
        CHECK(sh4der_depthfade_alpha(b, SH4DER_DEPTHFADE_FADE * 4.5f, 0) > 150u);    /* and comes round a turn further */
    }

    /* a span across the screen: 1 / depth is what runs evenly */
    CHECK(fabsf(sh4der_depthfade_span_depth(160.0f, 320.0f, 3.0f, 6.0f, 160.0f) - 3.0f) < 1e-4f && fabsf(sh4der_depthfade_span_depth(160.0f, 320.0f, 3.0f, 6.0f, 320.0f) - 6.0f) < 1e-4f);
    CHECK(fabsf(sh4der_depthfade_span_depth(160.0f, 320.0f, 3.0f, 6.0f, 240.0f) - 4.0f) < 1e-4f);    /* the middle of the span is depth 4, not 4.5 */

    /* the map's u: depth / turn, from 1 / w as from the depth */
    CHECK(fabsf(sh4der_depthfade_map_u(1.0f / 4.0f) - sh4der_depthfade_u(4.0f)) < 1e-4f);
    CHECK(fabsf(sh4der_depthfade_u(SH4DER_DEPTHFADE_TURN) - 1.0f) < 1e-6f);

    /* the offset colour: K1 in the top byte, K3 in the second, Q in the low byte */
    CHECK(sh4der_depthfade_kq(0u, 255u, 192u) == 0x0000ffc0u && sh4der_depthfade_kq(128u, 127u, 64u) == 0x80007f40u);

    /* a halo's values */
    CHECK(sh4der_depthfade_halo_prepare(&h, 4.0f) == 1);
    CHECK(fabsf(h.z - 0.25f) < 1e-6f && fabsf(h.z_far - 1.0f / (4.0f + SH4DER_DEPTHFADE_FADE)) < 1e-6f);
    CHECK(h.kq == sh4der_depthfade_kq(0u, 255u, sh4der_depthfade_q(4.0f)));
    CHECK(sh4der_depthfade_halo_prepare(&h, 0.0f) == 0 && h.z == 0.0f && h.kq == 0u);
    CHECK(sh4der_depthfade_halo_prepare(&h, -1.0f) == 0 && sh4der_depthfade_halo_prepare(&h, NAN) == 0);
    CHECK(sh4der_depthfade_halo_prepare(NULL, 4.0f) == 0);

    if (fails) printf("depthfade_test: %d FAILED\n", fails); else printf("depthfade_test: ok\n");
    return fails ? 1 : 0;
}
