/* SH4DER-PVR: host test of include/sh4der_clampblend.h (the colour clamp and the blends)

   test/clampblend_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.
   Needs: SH4ZAM

   Checks the clamp (open, the film print, each channel on its own, a floor over the ceiling), the factors (a factor and
   its inverse add to 256), that the named blends give what their names say for every pair of bytes (replace, screen
   never darker than either input and never clipped below 255, invert, add, multiply, shade), that the blend agrees
   with the film negatives' blend, that the three-layer subtract is max(d - s, 0) for every pair of bytes, the frame's
   pack, the colour from levels, and the glow's records.

   Build: gcc -O2 -std=gnu11 -Wall -Wextra -Werror -Iinclude -Ithird_party/sh4zam/include -Ithird_party/kosmaths/include
              test/clampblend_test.c third_party/sh4zam/source/sw/shz_xmtrx_sw.c -lm */

#include <stdio.h>
#include <math.h>
#include "sh4der_clampblend.h"
#include "sh4der_negative.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static uint32_t grey(unsigned v) { return 0xff000000u | (v << 16) | (v << 8) | v; }

static void clamp(void) {
    unsigned v, bad = 0u;

    for (v = 0; v < 256u; v++) {
        const uint32_t c = (v << 24) | (v << 16) | ((255u - v) << 8) | (v ^ 0x5au);
        const uint32_t f = sh4der_clampblend_clamp(grey(v), SH4DER_CLAMPBLEND_FILM_FLOOR, SH4DER_CLAMPBLEND_FILM_CEIL);
        const unsigned want = v < 20u ? 20u : v > 235u ? 235u : v;

        bad += sh4der_clampblend_clamp(c, SH4DER_CLAMPBLEND_OPEN_FLOOR, SH4DER_CLAMPBLEND_OPEN_CEIL) != c;
        bad += f != ((166u << 24) | (want << 16) | (want << 8) | want);
        /* one channel at a time: red's floor 77 lifts red alone */
        bad += ((sh4der_clampblend_clamp(grey(v), 0x004d0000u, 0xffffffffu) >> 16) & 255u) != (v < 77u ? 77u : v);
        bad += (sh4der_clampblend_clamp(grey(v), 0x004d0000u, 0xffffffffu) & 0xffffu) != ((v << 8) | v);
        /* a floor over the ceiling: this model gives the floor (what the chip gives has not been read back) */
        bad += (sh4der_clampblend_clamp(grey(v), 0x00c0c0c0u, 0xff404040u) & 0xffffffu) != 0xc0c0c0u;
    }
    CHECK(bad == 0u);
}

static void factors(void) {
    unsigned code, x, bad = 0u;

    CHECK(sh4der_clampblend_k(255u, 0) == 256u && sh4der_clampblend_k(255u, 1) == 0u && sh4der_clampblend_k(0u, 1) == 256u);
    for (code = 0; code < SH4DER_CLAMPBLEND_FACTORS; code += 2u)
        for (x = 0; x < 256u; x++) {
            const unsigned a = sh4der_clampblend_factor(code, x, x, x), b = sh4der_clampblend_factor(code + 1u, x, x, x);

            bad += a + b != 256u || a > 256u;
        }
    CHECK(bad == 0u);
    CHECK(sh4der_clampblend_factor(SH4DER_CLAMPBLEND_SRC_A, 9u, 40u, 200u) == 40u);
    CHECK(sh4der_clampblend_factor(SH4DER_CLAMPBLEND_INV_DST_A, 9u, 40u, 200u) == 56u);
    {
        unsigned s, d;

        CHECK(sh4der_clampblend_pair(SH4DER_CLAMPBLEND_SCREEN, &s, &d) && s == SH4DER_CLAMPBLEND_ONE && d == SH4DER_CLAMPBLEND_INV_OTHER);
        CHECK(!sh4der_clampblend_pair(SH4DER_CLAMPBLEND_BLENDS, &s, &d));
        CHECK(sh4der_clampblend_named(SH4DER_CLAMPBLEND_BLENDS, 0xffffffffu, 0x12345678u) == 0x12345678u);
    }
}

/* every pair of bytes, grey in both, through each named blend */
static void blends(void) {
    unsigned s, d, bad_rep = 0u, bad_scr = 0u, bad_inv = 0u, bad_add = 0u, bad_mul = 0u, bad_neg = 0u, bad_shade = 0u;

    for (s = 0; s < 256u; s++)
        for (d = 0; d < 256u; d++) {
            const unsigned scr = sh4der_clampblend_named(SH4DER_CLAMPBLEND_SCREEN, grey(s), grey(d)) & 255u;
            const unsigned mul = sh4der_clampblend_named(SH4DER_CLAMPBLEND_MULTIPLY, grey(s), grey(d)) & 255u;
            const unsigned add = sh4der_clampblend_named(SH4DER_CLAMPBLEND_ADD, grey(s), grey(d)) & 255u;
            const uint32_t sh = sh4der_clampblend_named(SH4DER_CLAMPBLEND_SHADE, (s << 24), grey(d));
            const unsigned k = s + (s == 255u);

            bad_rep += sh4der_clampblend_pixel(grey(s), grey(d), SH4DER_CLAMPBLEND_ONE, SH4DER_CLAMPBLEND_ZERO) != grey(s);
            bad_scr += scr < s || scr < d || scr != s + ((d * (256u - k)) >> 8);
            bad_scr += scr == 255u && (255u - s) * (255u - d) >= 255u;    /* white only where the true screen is within a level of it */
            bad_add += add != (s + d > 255u ? 255u : s + d);
            bad_mul += mul != ((d * k) >> 8) || mul > s || mul > d;
            bad_shade += (sh & 255u) != ((d * (256u - k)) >> 8);         /* black of alpha s: d x (1 - s) */
            bad_neg += (sh4der_clampblend_pixel(grey(s), grey(d), SH4DER_CLAMPBLEND_INV_OTHER, SH4DER_CLAMPBLEND_ZERO) & 255u) != sh4der_negative_channel(s, d, 0);
            bad_neg += (sh4der_clampblend_pixel(grey(s), grey(d), SH4DER_CLAMPBLEND_INV_OTHER, SH4DER_CLAMPBLEND_INV_OTHER) & 255u) != sh4der_negative_channel(s, d, 1);
        }
    for (d = 0; d < 256u; d++) bad_inv += (sh4der_clampblend_named(SH4DER_CLAMPBLEND_INVERT, 0xffffffffu, grey(d)) & 255u) != 255u - d;
    printf("clampblend: wrong over 65536 pairs: replace %u, screen %u, add %u, multiply %u, shade %u, against the negatives %u; invert %u of 256\n",
           bad_rep, bad_scr, bad_add, bad_mul, bad_shade, bad_neg, bad_inv);
    CHECK(bad_rep == 0u && bad_scr == 0u && bad_inv == 0u && bad_add == 0u && bad_mul == 0u && bad_shade == 0u && bad_neg == 0u);
    /* the shade through the film print's clamp: black at alpha 255 becomes 20 at alpha 166, so white under it keeps 90/256 */
    {
        const uint32_t layer = sh4der_clampblend_clamp(0xff000000u, SH4DER_CLAMPBLEND_FILM_FLOOR, SH4DER_CLAMPBLEND_FILM_CEIL);
        const uint32_t out = sh4der_clampblend_named(SH4DER_CLAMPBLEND_SHADE, layer, 0xffffffffu);

        CHECK(layer == 0xa6141414u);
        CHECK((out & 0xffffffu) == (((20u * 166u) >> 8) + ((255u * 90u) >> 8)) * 0x010101u);
    }
}

static void subtract(void) {
    unsigned s, d, bad = 0u;

    for (s = 0; s < 256u; s++)
        for (d = 0; d < 256u; d++) {
            const uint32_t dst = (d << 16) | (((d * 7u) & 255u) << 8) | (255u - d), sub = (s << 16) | (s << 8) | s;
            const uint32_t out = sh4der_clampblend_subtract(0xff000000u | dst, sub) & 0xffffffu;
            uint32_t want = 0u;
            unsigned sh;

            for (sh = 0; sh < 24u; sh += 8u) {
                const unsigned c = (dst >> sh) & 255u;

                want |= (uint32_t)(c > s ? c - s : 0u) << sh;
            }
            bad += out != want;
        }
    printf("clampblend: the three-layer subtract, %u of 65536 off max(d - s, 0)\n", bad);
    CHECK(bad == 0u);
}

static void misc(void) {
    CHECK(sh4der_clampblend_565(0xffffffu) == 0xffffu && sh4der_clampblend_565(0x070307u) == 0x0000u && sh4der_clampblend_565(0x0804f8u) == 0x083fu);
    CHECK(sh4der_clampblend_argb(1.0f, 0.0f, 0.5f, 2.0f) == 0xff0080ffu);
    CHECK(sh4der_clampblend_argb(0.08f, 0.92f, -1.0f, 0.3f) == 0x14eb004du);
}

static float area_(const sh4der_sqsend_rec_t *v, unsigned n) {
    float a = 0.0f;
    unsigned i;

    for (i = 2u; i < n; i++)
        a += 0.5f * fabsf((v[i - 1u].x - v[i - 2u].x) * (v[i].y - v[i - 2u].y) - (v[i].x - v[i - 2u].x) * (v[i - 1u].y - v[i - 2u].y));
    return a;
}

static void glow(void) {
    sh4der_sqsend_rec_t r[3u * SH4DER_CLAMPBLEND_SIDES_MAX + 2u];
    unsigned n, i;

    CHECK(sh4der_clampblend_glow(r, 2u, 0.0f, 0.0f, 1.0f, 2.0f, 1.0f, 0u, 0u) == 0u);
    CHECK(sh4der_clampblend_glow(r, SH4DER_CLAMPBLEND_SIDES_MAX + 1u, 0.0f, 0.0f, 1.0f, 2.0f, 1.0f, 0u, 0u) == 0u);
    CHECK(sh4der_clampblend_glow(r, 8u, 0.0f, 0.0f, 0.0f, 2.0f, 1.0f, 0u, 0u) == 0u);
    CHECK(sh4der_clampblend_glow(r, 8u, 0.0f, 0.0f, 3.0f, 3.0f, 1.0f, 0u, 0u) == 0u);
    for (n = 3u; n <= SH4DER_CLAMPBLEND_SIDES_MAX; n++) {
        const float poly = 0.5f * (float)n * sinf(2.0f * 3.14159265f / (float)n);
        const sh4der_sqsend_rec_t *ring = r + n;
        unsigned bad = 0u;

        CHECK(sh4der_clampblend_glow(r, n, 320.0f, 240.0f, 10.0f, 30.0f, 2.0f, 0xffff2e88u, 0x00000000u) == 3u * n + 2u);
        for (i = 0; i < n; i++) {
            const float dx = r[i].x - 320.0f, dy = r[i].y - 240.0f;

            bad += fabsf(sqrtf(dx * dx + dy * dy) - 10.0f) > 1e-3f || r[i].z != 2.0f || r[i].argb != 0xffff2e88u;
            bad += r[i].flags != (i + 1u == n ? 0xf0000000u : 0xe0000000u);
        }
        for (i = 0; i < 2u * n + 2u; i++) {
            const float dx = ring[i].x - 320.0f, dy = ring[i].y - 240.0f, want = (i & 1u) ? 30.0f : 10.0f;

            bad += fabsf(sqrtf(dx * dx + dy * dy) - want) > 1e-3f || ring[i].argb != ((i & 1u) ? 0u : 0xffff2e88u);
            bad += ring[i].flags != (i + 1u == 2u * n + 2u ? 0xf0000000u : 0xe0000000u);
        }
        CHECK(bad == 0u);
        CHECK(fabsf(area_(r, n) - 100.0f * poly) < 1e-2f * 100.0f * poly);           /* the core's strip covers it once */
        CHECK(fabsf(area_(ring, 2u * n + 2u) - 800.0f * poly) < 1e-2f * 800.0f * poly); /* the ring's strip covers the band once */
    }
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    clamp();
    factors();
    blends();
    subtract();
    misc();
    glow();
    if (fails) { fprintf(stderr, "clampblend_test: %d failed\n", fails); return 1; }
    printf("clampblend_test: ok\n");
    return 0;
}
