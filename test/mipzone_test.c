/* SH4DER-PVR: host test of include/sh4der_mipzone.h (zone hand-over for mip-level masks)

   test/mipzone_test.c
   Copyright (c) 2026 Jilted Valkyrie. See ../LICENSE.
   Needs: SH4ZAM

   Checks the blend of two RGB565 colours at its ends and its middle, a level's blend and copy (only that level's
   words change, a copy in parts gives the whole), and the roll-in: the cut only goes down, the bias stays in 4 .. 7,
   the edge between the two zones only comes nearer, and it stays where it is when a level changes hands.

   Build: gcc -O2 -std=gnu11 -Wall -Wextra -Werror -Iinclude -Ithird_party/sh4zam/include -Ithird_party/kosmaths/include
              test/mipzone_test.c third_party/sh4zam/source/sw/shz_xmtrx_sw.c -lm */

#include <stdio.h>
#include <string.h>
#include "sh4der_mipzone.h"

static int fails;
#define CHECK(c) do { if (!(c)) { fails++; fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

#define SIDE  64u
#define WORDS ((0xAB0u + 2u * SIDE * SIDE) / 2u)

static uint16_t ta[WORDS], tb[WORDS], dst[WORDS], keep[WORDS], lvl[SIDE * SIDE];

static void blend(void) {
    unsigned t, bad = 0u;

    CHECK(sh4der_mipzone_mix565(0x1234u, 0xfedcu, 0u) == 0x1234u);
    CHECK(sh4der_mipzone_mix565(0x1234u, 0xfedcu, 256u) == 0xfedcu);
    CHECK(sh4der_mipzone_mix565(0x1234u, 0xfedcu, 999u) == 0xfedcu);
    CHECK(sh4der_mipzone_mix565(0x0000u, 0xffffu, 128u) == ((16u << 11) | (32u << 5) | 16u));
    for (t = 0; t <= 256u; t++) bad += sh4der_mipzone_mix565(0xabcdu, 0xabcdu, t) != 0xabcdu;
    CHECK(bad == 0u);
    for (t = 1; t <= 256u; t++) {            /* black to white never goes back */
        const uint16_t a = sh4der_mipzone_mix565(0u, 0xffffu, t - 1u), b = sh4der_mipzone_mix565(0u, 0xffffu, t);

        bad += (b >> 11) < (a >> 11) || (b & 31u) < (a & 31u);
    }
    CHECK(bad == 0u);
}

static void levels(void) {
    const unsigned n = sh4der_mipmask_levels(SIDE);
    unsigned l, i, bad = 0u, got;

    CHECK(sh4der_mipmask_bytes(SIDE) == 2u * WORDS);
    CHECK(sh4der_mipzone_level_words(SIDE, 0u) == SIDE * SIDE && sh4der_mipzone_level_words(SIDE, n - 1u) == 1u);
    CHECK(sh4der_mipzone_level_words(SIDE, n) == 0u && sh4der_mipzone_level_words(96u, 0u) == 0u);
    for (i = 0; i < WORDS; i++) { ta[i] = (uint16_t)(i * 7u + 1u); tb[i] = (uint16_t)(i * 13u + 5u); }
    for (l = 0; l < n; l++) {
        const unsigned at = sh4der_mipmask_offset(SIDE, l) >> 1, w = sh4der_mipzone_level_words(SIDE, l);

        memcpy(dst, ta, sizeof dst);
        memcpy(keep, ta, sizeof keep);
        CHECK(sh4der_mipzone_mix_level(lvl, ta, tb, SIDE, l, 256u) == w);
        for (i = 0; i < w; i++) bad += lvl[i] != tb[at + i];
        CHECK(sh4der_mipzone_mix_level(lvl, ta, tb, SIDE, l, 0u) == w);
        for (i = 0; i < w; i++) bad += lvl[i] != ta[at + i];
        /* the whole level from the other texture, in three parts */
        got = sh4der_mipzone_copy_level(dst, tb, 1, SIDE, l, 0u, w / 3u);
        got += sh4der_mipzone_copy_level(dst, tb, 1, SIDE, l, got, w / 3u);
        got += sh4der_mipzone_copy_level(dst, tb, 1, SIDE, l, got, 100000u);
        CHECK(got == w);
        CHECK(sh4der_mipzone_copy_level(dst, tb, 1, SIDE, l, w, 4u) == 0u);
        for (i = 0; i < WORDS; i++) bad += dst[i] != ((i >= at && i < at + w) ? tb[i] : keep[i]);
        /* the same from the level's own words */
        memcpy(dst, ta, sizeof dst);
        (void)sh4der_mipzone_mix_level(lvl, ta, tb, SIDE, l, 256u);
        CHECK(sh4der_mipzone_copy_level(dst, lvl, 0, SIDE, l, 0u, w) == w);
        for (i = 0; i < WORDS; i++) bad += dst[i] != ((i >= at && i < at + w) ? tb[i] : keep[i]);
    }
    CHECK(bad == 0u);
}

static void roll(void) {
    const unsigned far = SH4DER_MIPZONE_FAR, steps = far * SH4DER_MIPZONE_BIAS_STEPS;
    unsigned cut, bias, k, last_cut = far, i, bad = 0u;
    float last_edge;

    CHECK(sh4der_mipzone_roll(0.0f, far, &cut, &bias) == 0u && cut == far && bias == SH4DER_MIPMASK_BIAS_ONE);
    CHECK(sh4der_mipzone_roll(-1.0f, far, &cut, &bias) == 0u && cut == far);
    CHECK(sh4der_mipzone_roll(1.0f, far, &cut, &bias) == steps && cut == 0u && bias == SH4DER_MIPMASK_BIAS_ONE);
    CHECK(sh4der_mipzone_roll(7.0f, far, &cut, &bias) == steps && cut == 0u);
    last_edge = sh4der_mipzone_edge(far, SH4DER_MIPMASK_BIAS_ONE);
    CHECK(last_edge == (float)(1u << far));
    for (i = 0; i <= 1000u; i++) {
        float e;

        k = sh4der_mipzone_roll((float)i * 0.001f, far, &cut, &bias);
        e = sh4der_mipzone_edge(cut, bias);
        bad += k > steps || cut > last_cut || bias < 4u || bias > 7u || e > last_edge * 1.0001f;
        /* a level changing hands leaves the edge within one bias step of where the last step put it */
        if (cut < last_cut && cut) bad += e < last_edge * 0.86f;
        last_cut = cut;
        last_edge = e;
    }
    CHECK(bad == 0u && last_cut == 0u && last_edge == 0.0f);
    /* a whole level of bias steps is one level: the edge under (cut, bias 8) is the edge under (cut - 1, bias 4) */
    for (cut = 1u; cut <= far; cut++) {
        const float a = sh4der_mipzone_edge(cut, 8u), b = cut > 1u ? sh4der_mipzone_edge(cut - 1u, 4u) : 1.0f;

        bad += a < b * 0.999f || a > b * 1.001f;
    }
    CHECK(bad == 0u);
}

int main(int argc, char **argv) {
    (void)argc;
    (void)argv;
    blend();
    levels();
    roll();
    if (fails) { printf("mipzone_test: %d FAILED\n", fails); return 1; }
    printf("mipzone_test: ok\n");
    return 0;
}
