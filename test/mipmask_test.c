/* SH4DER-PVR: host test of include/sh4der_mipmask.h (mip-level masks and 2-D curves)

   test/mipmask_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.
   Needs: SH4ZAM

   Checks the levels' offsets against the hardware manual's table for a 256 x 256 texture, the twiddle as a one-to-one
   order, the 8-bit cut, the level rule against the true footprint on screen-aligned and perspective quads (one level
   per doubling, the bias a quarter level per step, a quad turned on screen), the levels of D, the curve's shapes (zero
   outside the cone and past the reach, symmetric, the slats' gaps, the steps), the table's greys, and the beam's
   corners and their table places.

   Build: gcc -O2 -std=gnu11 -Wall -Wextra -Werror -Iinclude -Ithird_party/sh4zam/include -Ithird_party/kosmaths/include
              test/mipmask_test.c third_party/sh4zam/source/sw/shz_xmtrx_sw.c -lm */

#include <stdio.h>
#include <math.h>
#include <string.h>
#include "sh4der_mipmask.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static void layout(void) {
    static const unsigned want[9] = { 0xAAB0u, 0x2AB0u, 0xAB0u, 0x2B0u, 0xB0u, 0x30u, 0x10u, 0x8u, 0x6u };
    static uint8_t seen[64u * 64u];
    unsigned l, x, y, bad = 0u;

    CHECK(sh4der_mipmask_levels(256u) == 9u && sh4der_mipmask_levels(8u) == 4u && sh4der_mipmask_levels(1024u) == 11u);
    CHECK(sh4der_mipmask_levels(4u) == 0u && sh4der_mipmask_levels(96u) == 0u && sh4der_mipmask_levels(2048u) == 0u);
    for (l = 0; l < 9u; l++) bad += sh4der_mipmask_offset(256u, l) != want[l];
    CHECK(bad == 0u);
    CHECK(sh4der_mipmask_offset(256u, 9u) == 0u);
    CHECK(sh4der_mipmask_bytes(256u) == 0xAAB0u + 131072u && sh4der_mipmask_bytes(128u) == 0x2AB0u + 32768u);
    CHECK(sh4der_mipmask_twiddle(0, 0) == 0u && sh4der_mipmask_twiddle(0, 1) == 1u && sh4der_mipmask_twiddle(1, 0) == 2u && sh4der_mipmask_twiddle(1, 1) == 3u);
    memset(seen, 0, sizeof seen);
    for (y = 0; y < 64u; y++)
        for (x = 0; x < 64u; x++) {
            const unsigned i = sh4der_mipmask_twiddle(x, y);

            if (i < 64u * 64u) seen[i]++; else bad++;
        }
    for (x = 0; x < 64u * 64u; x++) bad += seen[x] != 1u;
    CHECK(bad == 0u);
    /* every level's words end where the next one's start; the 1 x 1 is word 3 */
    for (l = 0; l + 1u < 9u; l++) {
        const unsigned s = 256u >> (l + 1u);

        bad += sh4der_mipmask_index(256u, l + 1u, s - 1u, s - 1u) + 1u != sh4der_mipmask_offset(256u, l) / 2u;
    }
    CHECK(bad == 0u && sh4der_mipmask_index(256u, 8u, 0, 0) == 3u);
    {
        static uint16_t tex[(0xAAB0u + 131072u) / 2u];

        memset(tex, 0, sizeof tex);
        for (l = 0; l < 9u; l++) sh4der_mipmask_fill(tex, 256u, l, (uint16_t)(l + 1u));
        for (x = 3u, bad = 0u; x < sizeof tex / 2u; x++) {
            const uint16_t c = tex[x];

            bad += c == 0u;
        }
        CHECK(bad == 0u && tex[3] == 9u && tex[sizeof tex / 2u - 1u] == 1u);
    }
}

static void cut(void) {
    unsigned m;

    CHECK(sh4der_mipmask_cut8(1.0f) == 1.0f && sh4der_mipmask_cut8(255.0f) == 255.0f && sh4der_mipmask_cut8(257.0f) == 256.0f);
    CHECK(sh4der_mipmask_cut8(1.99999f) == 1.9921875f && sh4der_mipmask_cut8(0.75f) == 0.75f);
    CHECK(sh4der_mipmask_level(0.5f, 9u, &m) == 0u && m == 128u);
    CHECK(sh4der_mipmask_level(1.0f, 9u, &m) == 0u && m == 128u);
    CHECK(sh4der_mipmask_level(1.5f, 9u, &m) == 0u && m == 192u);
    CHECK(sh4der_mipmask_level(2.0f, 9u, &m) == 1u && m == 128u);
    CHECK(sh4der_mipmask_level(255.0f, 9u, &m) == 7u && m == 255u);
    CHECK(sh4der_mipmask_level(5000.0f, 9u, &m) == 8u);
    CHECK(sh4der_mipmask_len(3.0f, -1.0f) == 3.0f + 27146.0f / 65536.0f && sh4der_mipmask_len(0.0f, 2.0f) == 2.0f);
}

/* a screen rectangle 0 .. w by 0 .. h whose 1/w runs from qt (top) to qb (bottom), mapped as a floor: u from x about
   the middle times su, v = sv / q (both affine in (x, y) once multiplied by 1/w), turned by `ang` on the floor */
static void floor_quad(sh4der_sqsend_rec_t r[4], float w, float h, float qt, float qb, float su, float sv, float ang) {
    unsigned i;

    for (i = 0; i < 4u; i++) {
        const float x = (i & 1u) ? w : 0.0f, y = (i & 2u) ? h : 0.0f, q = qt + (qb - qt) * y / h;
        const float fx = (x - 0.5f * w) * su / q, fz = sv / q;

        r[i].flags = i == 3u ? 0xf0000000u : 0xe0000000u;
        r[i].x = x; r[i].y = y; r[i].z = q;
        r[i].u = cosf(ang) * fx - sinf(ang) * fz + 0.3f;
        r[i].v = sinf(ang) * fx + cosf(ang) * fz + 0.1f;
        r[i].argb = 0xffffffffu; r[i].oargb = 0u;
    }
}

static void rule(void) {
    sh4der_sqsend_rec_t r[4];
    float k, k2, d, d2, want;
    unsigned m, l, i, bad = 0u, steps = 0u, prev = 0u;

    /* a flat quad at 1/w 0.5, a quarter of a 256 texture across 64 pixels: one texel per pixel, whatever its depth */
    for (i = 0; i < 4u; i++) {
        r[i].x = (i & 1u) ? 64.0f : 0.0f; r[i].y = (i & 2u) ? 64.0f : 0.0f; r[i].z = 0.5f;
        r[i].u = (i & 1u) ? 0.25f : 0.0f; r[i].v = (i & 2u) ? 0.25f : 0.0f;
    }
    k = sh4der_mipmask_k(&r[0], &r[1], &r[2], 256u, SH4DER_MIPMASK_BIAS_ONE);
    d = sh4der_mipmask_d(k, 0.5f);
    printf("mipmask: flat quad, one texel per pixel: K %.4f, D %.4f\n", (double)k, (double)d);
    CHECK(fabsf(d - 1.0f) < 0.02f);
    k2 = sh4der_mipmask_k(&r[1], &r[2], &r[3], 256u, SH4DER_MIPMASK_BIAS_ONE);
    CHECK(fabsf(k2 - k) <= 1e-6f * k);
    CHECK(sh4der_mipmask_k(&r[0], &r[0], &r[2], 256u, 4u) == 0.0f);
    /* the bias: 8 doubles D, 2 halves it; 0 counts as 4 */
    CHECK(fabsf(sh4der_mipmask_k(&r[0], &r[1], &r[2], 256u, 8u) - 2.0f * k) < 0.01f * k);
    CHECK(fabsf(sh4der_mipmask_k(&r[0], &r[1], &r[2], 256u, 2u) - 0.5f * k) < 0.01f * k);
    CHECK(sh4der_mipmask_k(&r[0], &r[1], &r[2], 256u, 0u) == k);

    /* a floor: D falls with 1/w squared, so two levels per halving of 1/w, and the level never drops going up the screen */
    floor_quad(r, 256.0f, 128.0f, 0.025f, 0.9f, 1.0f / 128.0f, 0.02f, 0.0f);
    k = sh4der_mipmask_k(&r[0], &r[1], &r[2], 256u, SH4DER_MIPMASK_BIAS_ONE);
    for (i = 0; i < 128u; i++) {
        const float q = 0.025f + (0.9f - 0.025f) * ((float)(127u - i) + 0.5f) / 128.0f;

        l = sh4der_mipmask_level(sh4der_mipmask_d(k, q), 9u, &m);
        if (i && l < prev) bad++;
        steps += i && l != prev;
        prev = l;
    }
    printf("mipmask: floor, K %.4f, %u level changes up the screen, top level %u\n", (double)k, steps, prev);
    CHECK(bad == 0u && steps >= 6u);
    d = sh4der_mipmask_d(k, 0.4f);
    d2 = sh4der_mipmask_d(k, 0.2f);
    CHECK(d2 > 3.8f * d && d2 < 4.2f * d);
    /* against the footprint worked out in doubles at the screen origin, where the chip's numerators are exact */
    {
        const double q0 = r[0].z, du = (r[1].u - r[0].u) / 256.0, dv = ((double)r[2].v * r[2].z - (double)r[0].v * r[0].z) / 128.0;
        const double qy = (r[2].z - r[0].z) / 128.0, uq0 = (double)r[0].u * r[0].z, vq0 = (double)r[0].v * r[0].z;
        const double dudx = du, dvdx = (r[1].v - r[0].v) / 256.0;
        const double dudy = (((double)r[2].u * r[2].z - uq0) / 128.0 * q0 - uq0 * qy) / (q0 * q0);
        const double dvdy = (dv * q0 - vq0 * qy) / (q0 * q0);
        const double lx = fabs(dudx) > fabs(dvdx) ? fabs(dudx) + 0.41421 * fabs(dvdx) : fabs(dvdx) + 0.41421 * fabs(dudx);
        const double ly = fabs(dudy) > fabs(dvdy) ? fabs(dudy) + 0.41421 * fabs(dvdy) : fabs(dvdy) + 0.41421 * fabs(dudy);

        want = (float)((lx > ly ? lx : ly) * 256.0);
        d = sh4der_mipmask_d(k, (float)q0);
        printf("mipmask: floor at the origin, D %.3f against %.3f\n", (double)d, (double)want);
        CHECK(d <= want * 1.0001f && d > want * 0.97f);
    }
    /* turned on the floor, both numerators of a direction count; D stays within the length rule's 8 % of the turned-back one */
    floor_quad(r, 256.0f, 128.0f, 0.025f, 0.9f, 1.0f / 128.0f, 0.02f, 0.52f);
    k2 = sh4der_mipmask_k(&r[0], &r[1], &r[2], 256u, SH4DER_MIPMASK_BIAS_ONE);
    printf("mipmask: the floor turned 30 degrees: K %.4f against %.4f\n", (double)k2, (double)k);
    CHECK(k2 > 0.9f * k && k2 < 1.2f * k);
}

static void curves(void) {
    static uint16_t tex[SH4DER_MIPMASK_CURVE_TEX * SH4DER_MIPMASK_CURVE_TEX];
    unsigned s, i, j, bad = 0u, lit[SH4DER_MIPMASK_SHAPES], gaps = 0u, grey = 0u, kinds = 0u;
    uint16_t seen[8];
    unsigned nseen = 0u, k;

    for (s = 0; s < SH4DER_MIPMASK_SHAPES; s++) {
        lit[s] = 0u;
        for (j = 0; j < 64u; j++)
            for (i = 0; i < 64u; i++) {
                const float u = ((float)i + 0.5f) / 64.0f, v = ((float)j + 0.5f) / 64.0f;
                const float f = sh4der_mipmask_curve(s, u, v, SH4DER_MIPMASK_SPREAD), g = sh4der_mipmask_curve(s, 1.0f - u, v, SH4DER_MIPMASK_SPREAD);

                bad += f < 0.0f || f > 1.0f || fabsf(f - g) > 1e-4f;
                bad += fabsf(2.0f * u - 1.0f) > v && f != 0.0f;     /* outside the cone */
                lit[s] += f > 0.05f;
            }
        bad += sh4der_mipmask_curve(s, 0.5f, 1.2f, SH4DER_MIPMASK_SPREAD) != 0.0f || sh4der_mipmask_curve(s, 0.5f, 0.0f, SH4DER_MIPMASK_SPREAD) != 0.0f;
    }
    /* the slats: along a row across the beam, lit and dark runs */
    for (i = 1; i < 64u; i++) {
        const float a = sh4der_mipmask_curve(SH4DER_MIPMASK_SLAT, ((float)i - 0.5f) / 64.0f, 0.5f, SH4DER_MIPMASK_SPREAD);
        const float b = sh4der_mipmask_curve(SH4DER_MIPMASK_SLAT, ((float)i + 0.5f) / 64.0f, 0.5f, SH4DER_MIPMASK_SPREAD);

        gaps += (a > 0.0f) != (b > 0.0f);
    }
    printf("mipmask: lit texels soft %u, slats %u, rays %u, rings %u; edges across the slats %u\n", lit[0], lit[1], lit[2], lit[3], gaps);
    CHECK(bad == 0u && gaps >= 2u * SH4DER_MIPMASK_SLATS - 2u && lit[0] > 300u && lit[2] > 100u);
    /* the table: greys, at most steps + 1 kinds, the brightest near the lamp on the axis */
    sh4der_mipmask_curve_table(tex, 64u, SH4DER_MIPMASK_SOFT, SH4DER_MIPMASK_SPREAD, SH4DER_MIPMASK_STEPS);
    for (i = 0; i < 64u * 64u; i++) {
        const uint16_t c = tex[i];
        const unsigned r = c >> 11, g = (c >> 5) & 63u, b = c & 31u;

        grey += r != b || (g >> 1) != r;
        for (k = 0; k < nseen && seen[k] != c; k++) {}
        if (k == nseen && nseen < 8u) seen[nseen++] = c;
    }
    kinds = nseen;
    CHECK(grey == 0u && kinds <= SH4DER_MIPMASK_STEPS + 1u && kinds >= 3u);
    CHECK(tex[sh4der_mipmask_twiddle(32u, 12u)] > tex[sh4der_mipmask_twiddle(32u, 60u)]);
    CHECK(sh4der_mipmask_steps(0.3f, 4u) == 0.25f && sh4der_mipmask_steps(0.9f, 4u) == 1.0f && sh4der_mipmask_steps(0.3f, 0u) == 0.3f);
}

static void beam(void) {
    sh4der_sqsend_rec_t r[4];
    const float apex[3] = { 1.0f, 0.0f, -2.0f }, fwd[3] = { 0.0f, 0.0f, -1.0f }, right[3] = { 1.0f, 0.0f, 0.0f };

    CHECK(sh4der_mipmask_beam(r, apex, fwd, right, 0.0f, 0.1f, 0.4f, 0u) == 0u);
    CHECK(sh4der_mipmask_beam(r, apex, fwd, right, 10.0f, 0.2f, 0.4f, 0xff00ff00u) == 4u);
    CHECK(r[0].x == 0.8f && r[0].z == -2.0f && r[1].x == 1.2f && r[2].x == -3.0f && r[2].z == -12.0f && r[3].x == 5.0f);
    CHECK(r[2].u == 0.0f && r[3].u == 1.0f && r[2].v == 1.0f && r[0].v == 0.0f);
    CHECK(fabsf(r[0].u - 0.475f) < 1e-6f && fabsf(r[1].u - 0.525f) < 1e-6f);
    CHECK(r[3].flags == 0xf0000000u && r[0].flags == 0xe0000000u && r[1].argb == 0xff00ff00u);
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    layout();
    cut();
    rule();
    curves();
    beam();
    if (fails) { fprintf(stderr, "mipmask_test: %d failed\n", fails); return 1; }
    printf("mipmask_test: ok\n");
    return 0;
}
