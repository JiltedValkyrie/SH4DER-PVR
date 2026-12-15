/* SH4DER-PVR: host test of include/sh4der_fogcurve.h (fog curves)

   test/fogcurve_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.
   Needs: SH4ZAM

   Checks the table's index (each entry's scaled 1/w and distance), the far depth as the register holds it, the three
   curves (the smooth rise clear near and full far and never falling with distance, the layered one in its steps, the
   rings moved by their shift and repeating after one ring), what the chip's table gives a pixel (each entry's byte at
   its own scaled 1/w, interpolated between, clamped at both ends; the place in the table in entries, and the value at
   a place), the blends and the pack, the flash's shape and its
   limit of three per second, and the offset colour word.

   Build: gcc -O2 -std=gnu11 -Wall -Wextra -Werror -Iinclude -Ithird_party/sh4zam/include -Ithird_party/kosmaths/include
              test/fogcurve_test.c third_party/sh4zam/source/sw/shz_xmtrx_sw.c -lm */

#include <stdio.h>
#include <math.h>
#include "sh4der_fogcurve.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static int near_(float a, float b, float tol) { return fabsf(a - b) <= tol; }

static void index_(void) {
    unsigned k, bad = 0u;

    CHECK(sh4der_fogcurve_scale(0u) == 1.0f && sh4der_fogcurve_scale(16u) == 2.0f && sh4der_fogcurve_scale(128u) == 256.0f);
    CHECK(sh4der_fogcurve_scale(8u) == 1.5f && sh4der_fogcurve_scale(127u) == 248.0f);
    CHECK(near_(sh4der_fogcurve_depth(0u, 128.0f), 128.0f, 1e-3f) && near_(sh4der_fogcurve_depth(16u, 128.0f), 64.0f, 1e-3f));
    CHECK(near_(sh4der_fogcurve_depth(112u, 128.0f), 1.0f, 1e-4f));
    for (k = 0; k < 16u * 7u; k++)                 /* 16 entries for each halving of the distance */
        bad += !near_(sh4der_fogcurve_scale(k + 16u), 2.0f * sh4der_fogcurve_scale(k), 1e-4f);
    for (k = 0; k < 128u; k++) bad += !(sh4der_fogcurve_scale(k + 1u) > sh4der_fogcurve_scale(k));
    CHECK(bad == 0u);
}

static void far_(void) {
    float f;
    unsigned bad = 0u;

    CHECK(sh4der_fogcurve_far_held(128.0f) == 128.0f && sh4der_fogcurve_far_held(96.0f) == 96.0f);
    CHECK(sh4der_fogcurve_far_held(100.0f) == 100.0f && sh4der_fogcurve_far_held(129.0f) == 129.0f);
    CHECK(sh4der_fogcurve_far_held(129.5f) == 129.0f && sh4der_fogcurve_far_held(64.0f) == 64.0f);
    for (f = 1.0f; f < 1000.0f; f *= 1.0371f) {
        const float h = sh4der_fogcurve_far_held(f);

        bad += !(h <= f && h > f * (1.0f - 1.0f / 128.0f));
    }
    CHECK(bad == 0u);
}

static void curves(void) {
    sh4der_fogcurve_t c;
    float tbl[SH4DER_FOGCURVE_TABLE], t2[SH4DER_FOGCURVE_TABLE], smooth[SH4DER_FOGCURVE_TABLE];
    unsigned k, bad = 0u, seen[SH4DER_FOGCURVE_STEPS + 1u] = { 0 }, same = 0u, differ = 0u;

    sh4der_fogcurve_init(&c, SH4DER_FOGCURVE_SMOOTH);
    CHECK(c.near == SH4DER_FOGCURVE_NEAR && c.thick == SH4DER_FOGCURVE_THICK && c.peak == SH4DER_FOGCURVE_PEAK);
    sh4der_fogcurve_table(&c, SH4DER_FOGCURVE_FAR, smooth);
    for (k = 0; k < SH4DER_FOGCURVE_TABLE; k++) {
        const float d = sh4der_fogcurve_depth(k, SH4DER_FOGCURVE_FAR);

        if (d <= c.near) bad += smooth[k] != 0.0f;
        if (d >= c.thick) bad += !near_(smooth[k], c.peak, 1e-5f);
        if (k) bad += smooth[k] > smooth[k - 1u] + 1e-6f;   /* k grows toward the eye: never thicker nearer */
        bad += smooth[k] < 0.0f || smooth[k] > 1.0f;
    }
    CHECK(bad == 0u);
    CHECK(smooth[0] > 0.8f && smooth[128] == 0.0f);

    sh4der_fogcurve_init(&c, SH4DER_FOGCURVE_LAYERS);
    sh4der_fogcurve_table(&c, SH4DER_FOGCURVE_FAR, tbl);
    for (bad = 0u, k = 0; k < SH4DER_FOGCURVE_TABLE; k++) {
        const float s = tbl[k] / c.peak * (float)c.steps;
        const unsigned q = (unsigned)(s + 0.5f);

        bad += !near_(s, (float)q, 1e-4f) || q > c.steps;
        if (q <= c.steps) seen[q]++;
        if (k) bad += tbl[k] > tbl[k - 1u] + 1e-6f;
    }
    CHECK(bad == 0u);
    for (k = 0; k <= SH4DER_FOGCURVE_STEPS; k++) CHECK(seen[k] > 0u);

    sh4der_fogcurve_init(&c, SH4DER_FOGCURVE_RINGS);
    c.shift = 2.5f;
    sh4der_fogcurve_table(&c, SH4DER_FOGCURVE_FAR, tbl);
    c.shift = 2.5f + c.ring;
    sh4der_fogcurve_table(&c, SH4DER_FOGCURVE_FAR, t2);
    for (bad = 0u, k = 0; k < SH4DER_FOGCURVE_TABLE; k++) {
        same += near_(tbl[k], t2[k], 1e-4f);
        bad += tbl[k] > smooth[k] + 1e-5f || tbl[k] < SH4DER_FOGCURVE_RING_LOW * smooth[k] - 1e-5f;
    }
    c.shift = 2.5f + 0.5f * c.ring;
    sh4der_fogcurve_table(&c, SH4DER_FOGCURVE_FAR, t2);
    for (k = 0; k < SH4DER_FOGCURVE_TABLE; k++) differ += smooth[k] > 0.1f && !near_(tbl[k], t2[k], 0.05f);
    CHECK(bad == 0u && same == SH4DER_FOGCURVE_TABLE && differ > 40u);
    printf("fogcurve: smooth far %.3f, entry 64 (%.1f m) %.3f; rings moved half a ring change %u entries\n",
           (double)smooth[0], (double)sh4der_fogcurve_depth(64u, SH4DER_FOGCURVE_FAR), (double)smooth[64], differ);
}

/* the chip's read of the table: at each entry's own scaled 1/w its byte; between two entries a straight line */
static void lookup(void) {
    sh4der_fogcurve_t c;
    float tbl[SH4DER_FOGCURVE_TABLE];
    const float far = 128.0f;
    unsigned k, bad = 0u, step = 0u;
    float last, x;

    sh4der_fogcurve_init(&c, SH4DER_FOGCURVE_SMOOTH);
    sh4der_fogcurve_table(&c, far, tbl);
    last = sh4der_fogcurve_at(tbl, far, 1.0f / far);
    for (k = 0; k < 128u; k++) {
        const float at = sh4der_fogcurve_at(tbl, far, sh4der_fogcurve_scale(k) / far);
        const float mid = sh4der_fogcurve_at(tbl, far, 0.5f * (sh4der_fogcurve_scale(k) + sh4der_fogcurve_scale(k + 1u)) / far);

        bad += !near_(at, (float)sh4der_fogcurve_byte(tbl[k]) / 255.0f, 1e-5f);
        bad += !near_(mid, 0.5f * (float)(sh4der_fogcurve_byte(tbl[k]) + sh4der_fogcurve_byte(tbl[k + 1u])) / 255.0f, 2e-3f);
    }
    CHECK(bad == 0u);
    /* beyond the far depth: entry 0's byte; nearer than far / 256: between 127 and 128 */
    CHECK(near_(sh4der_fogcurve_at(tbl, far, 0.1f / far), (float)sh4der_fogcurve_byte(tbl[0]) / 255.0f, 1e-6f));
    CHECK(sh4der_fogcurve_at(tbl, far, 1000.0f) <= (float)sh4der_fogcurve_byte(tbl[127]) / 255.0f + 1e-6f);
    /* walking from far to near the smooth curve's value never rises, and no step is larger than one entry's */
    for (x = 1.0f; x < 255.0f; x *= 1.003f) {
        const float v = sh4der_fogcurve_at(tbl, far, x / far);

        bad += v > last + 1e-6f;
        step += last - v > 0.08f;
        last = v;
    }
    CHECK(bad == 0u && step == 0u);
    CHECK(near_(sh4der_fogcurve_at_depth(tbl, far, 200.0f), sh4der_fogcurve_at(tbl, far, 1.0f / 200.0f), 1e-6f));
    CHECK(sh4der_fogcurve_at_depth(tbl, far, 1.0f) == 0.0f);

    /* the place in the table: each entry's own scaled 1/w lands on it, half way between two entries on k + 0.5, the
       ends held; the value at a place is the straight line between the two entries' bytes */
    for (bad = 0u, k = 0; k < 128u; k++) {
        const float mid = 0.5f * (sh4der_fogcurve_scale(k) + sh4der_fogcurve_scale(k + 1u));

        bad += !near_(sh4der_fogcurve_entry(far, sh4der_fogcurve_scale(k) / far), (float)k, 1e-3f);
        bad += !near_(sh4der_fogcurve_entry(far, mid / far), (float)k + 0.5f, 1e-3f);
        bad += !near_(sh4der_fogcurve_at_entry(tbl, (float)k + 0.25f),
                      (0.75f * (float)sh4der_fogcurve_byte(tbl[k]) + 0.25f * (float)sh4der_fogcurve_byte(tbl[k + 1u])) / 255.0f, 1e-5f);
    }
    CHECK(bad == 0u);
    CHECK(sh4der_fogcurve_entry(far, 0.0f) == 0.0f && sh4der_fogcurve_entry(far, 1000.0f) < 128.0f && sh4der_fogcurve_entry(far, 1000.0f) > 127.9f);
    CHECK(near_(sh4der_fogcurve_at_entry(tbl, -3.0f), (float)sh4der_fogcurve_byte(tbl[0]) / 255.0f, 1e-6f));
    CHECK(sh4der_fogcurve_at_entry(tbl, 500.0f) <= (float)sh4der_fogcurve_byte(tbl[127]) / 255.0f + 1e-6f);
    CHECK(near_(sh4der_fogcurve_entry(64.0f, 1.0f / 16.0f), 32.0f, 1e-4f));   /* 16 m with the far depth 64: two halvings */
}

static void blends(void) {
    unsigned a, d, bad = 0u;

    for (d = 0; d < 256u; d++) {
        const uint32_t under = (d << 16) | ((255u - d) << 8) | (d / 2u);

        bad += sh4der_fogcurve_mode2(0xffffffu, under, 0u, 0) != under;          /* alpha 0: the picture kept */
        bad += sh4der_fogcurve_mode2(0x123456u, under, 255u, 0) != 0x123456u;    /* alpha 255: the fog colour */
        bad += sh4der_fogcurve_mode2(0xffffffu, under, 0u, 1) != under;          /* added at 0: nothing */
        bad += sh4der_fogcurve_mode2(0xffffffu, under, 255u, 1) != 0xffffffu;    /* added at 255 over anything: held at 255 */
        bad += sh4der_fogcurve_vertex_mix(under, 0xffffffu, 0u) != under;
        bad += sh4der_fogcurve_vertex_mix(under, 0xffffffu, 255u) != 0xffffffu;
        for (a = 0; a < 256u; a++) {                                             /* never past either end */
            const uint32_t m = sh4der_fogcurve_vertex_mix(0x000000u, 0xffffffu, a), g = (m >> 8) & 255u;

            bad += g > a || g + 1u < a;
        }
    }
    CHECK(bad == 0u);
    CHECK(sh4der_fogcurve_mode2(0xffffffu, 0x000000u, 128u, 0) == 0x7f7f7fu);
    CHECK(sh4der_fogcurve_565(0xffffffu) == 0xffffu && sh4der_fogcurve_565(0x000000u) == 0u && sh4der_fogcurve_565(0x00ff00u) == 0x07e0u);
    CHECK(sh4der_fogcurve_565(0x0408ffu) == (uint16_t)((0u << 11) | (2u << 5) | 31u));
}

static void flash(void) {
    const float len = SH4DER_FOGCURVE_FLASH_S;
    float t, last = 1.0f;
    unsigned bad = 0u;

    CHECK(sh4der_fogcurve_flash(-0.001f, len) == 0.0f && sh4der_fogcurve_flash(0.0f, len) == 1.0f);
    CHECK(sh4der_fogcurve_flash(0.39f * len, len) == 1.0f && sh4der_fogcurve_flash(len, len) == 0.0f);
    CHECK(sh4der_fogcurve_flash(0.05f, 0.0f) == 0.0f);
    for (t = 0.0f; t < len; t += len / 64.0f) {
        const float f = sh4der_fogcurve_flash(t, len);

        bad += f > last + 1e-6f || f < 0.0f;
        last = f;
    }
    CHECK(bad == 0u && last < 0.05f);
    CHECK(near_(sh4der_fogcurve_flash(0.7f * len, len), 0.5f, 1e-4f));
    /* under three flashes per second, and a flash ends before the next may start */
    CHECK(SH4DER_FOGCURVE_FLASH_GAP > 1.0f / 3.0f && SH4DER_FOGCURVE_FLASH_GAP > SH4DER_FOGCURVE_FLASH_S);
    CHECK(!sh4der_fogcurve_flash_ok(0.2f) && sh4der_fogcurve_flash_ok(SH4DER_FOGCURVE_FLASH_GAP));
    CHECK(sh4der_fogcurve_oargb(0.0f) == 0u && sh4der_fogcurve_oargb(1.0f) == 0xff000000u);
    CHECK(sh4der_fogcurve_oargb(0.5f) == 0x80000000u && sh4der_fogcurve_oargb(7.0f) == 0xff000000u && sh4der_fogcurve_oargb(-1.0f) == 0u);
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    index_();
    far_();
    curves();
    lookup();
    blends();
    flash();
    if (fails) { fprintf(stderr, "fogcurve_test: %d failed\n", fails); return 1; }
    printf("fogcurve_test: ok\n");
    return 0;
}
